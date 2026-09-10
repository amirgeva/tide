#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <boost/json/fwd.hpp>

// Per-token entry in our internal semantic-tokens cache, decoded from the
// LSP delta-encoded form into absolute (line, col) coordinates.
struct SemanticToken
{
	int line{0};
	int col{0};
	int length{0};
	std::string kind; // tokenType name from the server's legend (e.g. "function")
};

// Minimal client of the Language Server Protocol over stdio. Spawns a server
// process (clangd by default), drives the JSON-RPC framing in poll(), and
// surfaces the small subset we currently need: didOpen/didChange/didClose
// document sync and full-document semantic tokens.
class LspClient
{
public:
	LspClient();
	~LspClient();

	LspClient(const LspClient&) = delete;
	LspClient& operator=(const LspClient&) = delete;

	// Spawn the server. `program` is looked up via PATH. Returns false if
	// the process couldn't be started; the editor should treat that as
	// "no LSP available" (no highlighting, no diagnostics) and continue.
	bool start(const std::filesystem::path& project_root,
		const std::string& program = "clangd");
	void shutdown();
	bool is_alive() const { return m_Pid > 0 && !m_Crashed; }

	// Polled from the main loop. Reads incoming bytes, dispatches messages,
	// flushes pending writes, and fires debounced didChange when due.
	void poll();

	// Document lifecycle. Calls before initialize completes are queued and
	// fired in order once the server replies to "initialize".
	void did_open(const std::filesystem::path& file, const std::string& text);
	void did_close(const std::filesystem::path& file);
	// Records the new contents and starts (or refreshes) the per-document
	// debounce timer; the actual didChange notification fires after
	// `change_debounce_ms` milliseconds of inactivity.
	void note_changed(const std::filesystem::path& file, const std::string& text);

	// Asks the server for the file's full semantic-tokens set. The callback
	// fires on the main loop when the response arrives. Multiple in-flight
	// requests are coalesced — each new call overrides the previous one's
	// pending callback.
	void request_semantic_tokens(const std::filesystem::path& file,
		std::function<void(std::vector<SemanticToken>)> cb);

	void set_change_debounce_ms(int ms) { m_DebounceMs = ms; }

private:
	struct DocState
	{
		int  version{0};
		std::string text;
		std::chrono::steady_clock::time_point pending_change_at{};
		bool change_pending{false};
		std::function<void(std::vector<SemanticToken>)> tokens_cb;
	};

	// I/O scaffolding -----------------------------------------------------
	pid_t   m_Pid{-1};
	int     m_StdinFd{-1};
	int     m_StdoutFd{-1};
	std::string m_Recv;
	std::string m_Send;
	bool    m_Crashed{false};

	// JSON-RPC ------------------------------------------------------------
	int m_NextId{1};
	std::map<int, std::function<void(const boost::json::value&, bool /*error*/)>>
		m_Pending;

	// Queued actions that need the server to be initialized before sending.
	bool m_Initialized{false};
	std::vector<std::function<void()>> m_PendingInit;

	// Server capabilities -------------------------------------------------
	std::vector<std::string> m_TokenTypes;
	std::vector<std::string> m_TokenModifiers;

	// Open documents keyed by URI.
	std::unordered_map<std::string, DocState> m_Docs;

	int m_DebounceMs{1000};

	// Helpers -------------------------------------------------------------
	void  drain_writes();
	void  drain_reads();
	void  parse_messages();
	void  dispatch(const boost::json::value& msg);
	int   send_request(const std::string& method, boost::json::value params,
		std::function<void(const boost::json::value&, bool)> cb);
	void  send_notification(const std::string& method, boost::json::value params);
	void  send_message(boost::json::value msg);
	void  emit_did_change(const std::string& uri);
	void  emit_did_open(const std::string& uri, const std::string& text);
	// Fire a semanticTokens/full request. The response handler looks up the
	// document's tokens_cb at delivery time rather than capturing it, so a
	// did_close() in between safely turns the response into a no-op.
	void  send_tokens_request(const std::string& uri);
	std::vector<SemanticToken> decode_tokens(const boost::json::value& data) const;

	static std::string path_to_uri(const std::filesystem::path& p);
};
