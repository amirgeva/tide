#include "lsp_client.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <boost/json.hpp>

namespace json = boost::json;
namespace fs = std::filesystem;
using clock_t_ = std::chrono::steady_clock;

namespace
{
	void set_nonblock(int fd)
	{
		int flags = ::fcntl(fd, F_GETFL, 0);
		if (flags >= 0) ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
	}
}

LspClient::LspClient() = default;

LspClient::~LspClient() { shutdown(); }

std::string LspClient::path_to_uri(const fs::path& p)
{
	std::error_code ec;
	fs::path abs = fs::weakly_canonical(p, ec);
	if (ec) abs = p;
	std::string s = abs.string();
	std::string out = "file://";
	for (char c : s)
	{
		// RFC 3986 reserved/unreserved-ish: be conservative and percent-encode
		// anything that isn't an unreserved path char.
		if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
			|| (c >= '0' && c <= '9')
			|| c == '-' || c == '.' || c == '_' || c == '~'
			|| c == '/' || c == ':')
			out.push_back(c);
		else
		{
			char buf[8];
			std::snprintf(buf, sizeof(buf), "%%%02X", static_cast<unsigned char>(c));
			out.append(buf);
		}
	}
	return out;
}

bool LspClient::start(const fs::path& project_root, const std::string& program)
{
	if (m_Pid > 0) return true;
	// A server that has exited leaves us writing into a pipe with no reader.
	// Without this, that write() delivers SIGPIPE and kills the whole editor
	// instead of surfacing EPIPE, which drain_writes() turns into m_Crashed.
	::signal(SIGPIPE, SIG_IGN);
	int in_pipe[2];
	int out_pipe[2];
	if (::pipe(in_pipe)  < 0) return false;
	if (::pipe(out_pipe) < 0) { ::close(in_pipe[0]); ::close(in_pipe[1]); return false; }

	pid_t pid = ::fork();
	if (pid < 0)
	{
		::close(in_pipe[0]); ::close(in_pipe[1]);
		::close(out_pipe[0]); ::close(out_pipe[1]);
		return false;
	}
	if (pid == 0)
	{
		::dup2(in_pipe[0], STDIN_FILENO);
		::dup2(out_pipe[1], STDOUT_FILENO);
		// Forward stderr to /dev/null so the server's chatter doesn't paint
		// on top of our screen.
		int devnull = ::open("/dev/null", O_WRONLY);
		if (devnull >= 0) { ::dup2(devnull, STDERR_FILENO); ::close(devnull); }
		::close(in_pipe[0]); ::close(in_pipe[1]);
		::close(out_pipe[0]); ::close(out_pipe[1]);
		::execlp(program.c_str(), program.c_str(),
			"--background-index", static_cast<char*>(nullptr));
		_exit(127);
	}
	::close(in_pipe[0]);
	::close(out_pipe[1]);
	m_StdinFd  = in_pipe[1];
	m_StdoutFd = out_pipe[0];
	// Both ends non-blocking: reads are polled, and a write must never park
	// the UI thread if the server stops draining its stdin.
	set_nonblock(m_StdoutFd);
	set_nonblock(m_StdinFd);
	m_Pid = pid;

	// initialize handshake
	json::object cap;
	cap["textDocument"] = json::object{
		{"semanticTokens", json::object{
			{"dynamicRegistration", false},
			{"requests", json::object{ {"full", true} }},
			{"tokenTypes", json::array{
				"namespace","type","class","enum","interface","struct",
				"typeParameter","parameter","variable","property","enumMember",
				"event","function","method","macro","keyword","modifier",
				"comment","string","number","regexp","operator"}},
			{"tokenModifiers", json::array{
				"declaration","definition","readonly","static","deprecated",
				"abstract","async","modification","documentation","defaultLibrary"}},
			{"formats", json::array{"relative"}}
		}}
	};

	json::object params;
	params["processId"] = static_cast<int>(::getpid());
	params["rootUri"]   = path_to_uri(project_root);
	params["capabilities"] = std::move(cap);

	send_request("initialize", json::value(std::move(params)),
		[this](const json::value& result, bool err) {
			if (err) { m_Crashed = true; return; }
			if (auto* obj = result.if_object())
			{
				if (auto* caps = obj->if_contains("capabilities"))
				{
					if (auto* o = caps->if_object())
					{
						if (auto* st = o->if_contains("semanticTokensProvider"))
						{
							if (auto* sto = st->if_object())
							{
								if (auto* legend = sto->if_contains("legend"))
								{
									if (auto* lo = legend->if_object())
									{
										if (auto* tt = lo->if_contains("tokenTypes"))
										{
											if (auto* arr = tt->if_array())
												for (const auto& v : *arr)
													m_TokenTypes.push_back(std::string(v.as_string().c_str()));
										}
										if (auto* tm = lo->if_contains("tokenModifiers"))
										{
											if (auto* arr = tm->if_array())
												for (const auto& v : *arr)
													m_TokenModifiers.push_back(std::string(v.as_string().c_str()));
										}
									}
								}
							}
						}
					}
				}
			}
			send_notification("initialized", json::value(json::object{}));
			m_Initialized = true;
			for (auto& fn : m_PendingInit) fn();
			m_PendingInit.clear();
		});
	return true;
}

void LspClient::shutdown()
{
	if (m_Pid <= 0) return;
	// Best-effort polite shutdown; the server may already be dead.
	// Only bother if it hasn't already been flagged as gone.
	if (m_StdinFd >= 0 && !m_Crashed)
	{
		send_request("shutdown", json::value(json::object{}),
			[](const json::value&, bool) {});
		send_notification("exit", json::value(json::object{}));
		drain_writes();
		::close(m_StdinFd);
		m_StdinFd = -1;
	}
	if (m_StdinFd >= 0) { ::close(m_StdinFd); m_StdinFd = -1; }
	if (m_StdoutFd >= 0) { ::close(m_StdoutFd); m_StdoutFd = -1; }
	int status = 0;
	::waitpid(m_Pid, &status, WNOHANG);
	::kill(m_Pid, SIGTERM);
	::waitpid(m_Pid, &status, 0);
	m_Pid = -1;
}

void LspClient::send_message(json::value msg)
{
	std::string body = json::serialize(msg);
	std::string header = "Content-Length: "
		+ std::to_string(body.size()) + "\r\n\r\n";
	m_Send.append(header);
	m_Send.append(body);
}

void LspClient::send_notification(const std::string& method, json::value params)
{
	json::object o;
	o["jsonrpc"] = "2.0";
	o["method"]  = method;
	o["params"]  = std::move(params);
	send_message(json::value(std::move(o)));
}

int LspClient::send_request(const std::string& method, json::value params,
	std::function<void(const json::value&, bool)> cb)
{
	const int id = m_NextId++;
	json::object o;
	o["jsonrpc"] = "2.0";
	o["id"]      = id;
	o["method"]  = method;
	o["params"]  = std::move(params);
	m_Pending.emplace(id, std::move(cb));
	send_message(json::value(std::move(o)));
	return id;
}

void LspClient::drain_writes()
{
	if (m_StdinFd < 0 || m_Crashed) return;
	while (!m_Send.empty())
	{
		ssize_t n = ::write(m_StdinFd, m_Send.data(), m_Send.size());
		if (n > 0) m_Send.erase(0, size_t(n));
		else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
		else { m_Crashed = true; return; }
	}
}

void LspClient::drain_reads()
{
	if (m_StdoutFd < 0) return;
	char buf[8192];
	for (;;)
	{
		ssize_t n = ::read(m_StdoutFd, buf, sizeof(buf));
		if (n > 0) m_Recv.append(buf, size_t(n));
		else if (n == 0) { m_Crashed = true; return; }
		else
		{
			if (errno == EAGAIN || errno == EWOULDBLOCK) return;
			m_Crashed = true; return;
		}
	}
}

void LspClient::parse_messages()
{
	while (true)
	{
		size_t hend = m_Recv.find("\r\n\r\n");
		if (hend == std::string::npos) return;

		std::string headers = m_Recv.substr(0, hend);
		long content_length = -1;
		size_t pos = 0;
		while (pos < headers.size())
		{
			size_t eol = headers.find("\r\n", pos);
			if (eol == std::string::npos) eol = headers.size();
			std::string line = headers.substr(pos, eol - pos);
			pos = eol + 2;
			auto colon = line.find(':');
			if (colon == std::string::npos) continue;
			std::string name = line.substr(0, colon);
			for (auto& c : name)
				c = char(std::tolower(static_cast<unsigned char>(c)));
			if (name == "content-length")
			{
				size_t v = colon + 1;
				while (v < line.size() && std::isspace(static_cast<unsigned char>(line[v]))) ++v;
				content_length = std::strtol(line.c_str() + v, nullptr, 10);
			}
		}
		if (content_length < 0)
		{
			m_Recv.erase(0, hend + 4);
			continue;
		}
		const size_t total = hend + 4 + size_t(content_length);
		if (m_Recv.size() < total) return;
		std::string body = m_Recv.substr(hend + 4, size_t(content_length));
		m_Recv.erase(0, total);

		boost::system::error_code ec;
		json::value v = json::parse(body, ec);
		if (!ec) dispatch(v);
	}
}

void LspClient::dispatch(const json::value& msg)
{
	if (auto* obj = msg.if_object())
	{
		auto idit = obj->find("id");
		auto methit = obj->find("method");
		const bool has_id = idit != obj->end() && !idit->value().is_null();
		const bool has_method = methit != obj->end();
		if (has_id && !has_method)
		{
			// Response.
			int id = 0;
			if (idit->value().is_int64()) id = int(idit->value().as_int64());
			auto pit = m_Pending.find(id);
			if (pit == m_Pending.end()) return;
			auto cb = std::move(pit->second);
			m_Pending.erase(pit);
			bool err = obj->contains("error");
			const json::value* result = obj->if_contains("result");
			cb(result ? *result : json::value(), err);
			return;
		}
		if (has_id && has_method)
		{
			// Server -> client request (e.g. window/workDoneProgress/create,
			// client/registerCapability). We implement none of them, but a
			// well-behaved client must still answer or the server may wait
			// on the reply indefinitely. Decline with MethodNotFound.
			json::object err;
			err["code"]    = -32601;
			err["message"] = "method not supported by client";
			json::object reply;
			reply["jsonrpc"] = "2.0";
			reply["id"]      = idit->value();
			reply["error"]   = std::move(err);
			send_message(json::value(std::move(reply)));
			return;
		}
		// Plain notification (publishDiagnostics, progress, ...): ignored.
	}
}

void LspClient::poll()
{
	if (m_Pid <= 0 || m_Crashed) return;
	drain_writes();
	drain_reads();
	parse_messages();

	// Check per-document debounces.
	const auto now = clock_t_::now();
	for (auto& kv : m_Docs)
	{
		DocState& d = kv.second;
		if (!d.change_pending) continue;
		auto due = d.pending_change_at
			+ std::chrono::milliseconds(m_DebounceMs);
		if (now >= due)
		{
			d.change_pending = false;
			emit_did_change(kv.first);
			// Refresh semantic tokens after the document settles.
			if (d.tokens_cb)
				send_tokens_request(kv.first);
		}
	}
	drain_writes();
}

void LspClient::emit_did_open(const std::string& uri, const std::string& text)
{
	json::object td;
	td["uri"]        = uri;
	td["languageId"] = "cpp";
	td["version"]    = 1;
	td["text"]       = text;
	json::object p;
	p["textDocument"] = std::move(td);
	send_notification("textDocument/didOpen", json::value(std::move(p)));
}

void LspClient::emit_did_change(const std::string& uri)
{
	auto it = m_Docs.find(uri);
	if (it == m_Docs.end()) return;
	DocState& d = it->second;
	d.version++;
	json::object td;
	td["uri"]     = uri;
	td["version"] = d.version;
	json::object change;
	change["text"] = d.text;
	json::array changes;
	changes.push_back(json::value(std::move(change)));
	json::object p;
	p["textDocument"]   = std::move(td);
	p["contentChanges"] = std::move(changes);
	send_notification("textDocument/didChange", json::value(std::move(p)));
}

void LspClient::send_tokens_request(const std::string& uri)
{
	json::object p;
	p["textDocument"] = json::object{ {"uri", uri} };
	send_request("textDocument/semanticTokens/full",
		json::value(std::move(p)),
		[this, uri](const json::value& result, bool err) {
			if (err) return;
			auto it = m_Docs.find(uri);
			if (it == m_Docs.end() || !it->second.tokens_cb) return;
			std::vector<SemanticToken> toks;
			if (auto* obj = result.if_object())
				if (auto* data = obj->if_contains("data"))
					toks = decode_tokens(*data);
			it->second.tokens_cb(std::move(toks));
		});
}

void LspClient::did_open(const fs::path& file, const std::string& text)
{
	const std::string uri = path_to_uri(file);
	auto& d = m_Docs[uri];
	d.text = text;
	auto fn = [this, uri, text]() { emit_did_open(uri, text); };
	if (m_Initialized) fn();
	else m_PendingInit.push_back(std::move(fn));
}

void LspClient::did_close(const fs::path& file)
{
	const std::string uri = path_to_uri(file);
	auto fn = [this, uri]() {
		json::object td; td["uri"] = uri;
		json::object p;  p["textDocument"] = std::move(td);
		send_notification("textDocument/didClose", json::value(std::move(p)));
		m_Docs.erase(uri);
	};
	if (m_Initialized) fn();
	else m_PendingInit.push_back(std::move(fn));
}

void LspClient::note_changed(const fs::path& file, const std::string& text)
{
	const std::string uri = path_to_uri(file);
	auto& d = m_Docs[uri];
	d.text = text;
	d.change_pending = true;
	d.pending_change_at = clock_t_::now();
}

void LspClient::request_semantic_tokens(const fs::path& file,
	std::function<void(std::vector<SemanticToken>)> cb)
{
	if (file.empty() || !cb) return; // sentinel from internal callers
	const std::string uri = path_to_uri(file);
	auto& d = m_Docs[uri];
	d.tokens_cb = cb;
	auto fn = [this, uri]() { send_tokens_request(uri); };
	if (m_Initialized) fn();
	else m_PendingInit.push_back(std::move(fn));
}

std::vector<SemanticToken> LspClient::decode_tokens(const json::value& data) const
{
	std::vector<SemanticToken> out;
	const auto* arr = data.if_array();
	if (!arr) return out;
	int line = 0, col = 0;
	for (size_t i = 0; i + 4 < arr->size(); i += 5)
	{
		int dl = int((*arr)[i].as_int64());
		int ds = int((*arr)[i + 1].as_int64());
		int len = int((*arr)[i + 2].as_int64());
		int ttype = int((*arr)[i + 3].as_int64());
		// modifiers ignored for now: int(*arr)[i + 4].as_int64()
		if (dl > 0) { line += dl; col = ds; }
		else { col += ds; }
		SemanticToken t;
		t.line = line;
		t.col = col;
		t.length = len;
		if (ttype >= 0 && size_t(ttype) < m_TokenTypes.size())
			t.kind = m_TokenTypes[size_t(ttype)];
		out.push_back(std::move(t));
	}
	return out;
}
