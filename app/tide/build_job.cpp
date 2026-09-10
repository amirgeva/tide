#include "build_job.h"

#include <cerrno>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

namespace
{
	// pclose() returns a waitpid()-style status; unpack the real exit code.
	int decode_exit_status(int status)
	{
		if (status == -1) return -1;
		return WIFEXITED(status) ? WEXITSTATUS(status) : status;
	}
}

BuildJob::BuildJob(const std::string& command, std::shared_ptr<OutputView> sink)
	: m_Sink(std::move(sink))
{
	std::string cmd = command + " 2>&1";
	m_Fp = ::popen(cmd.c_str(), "r");
	if (!m_Fp)
	{
		if (m_Sink) m_Sink->append_line(xstring("Failed to spawn: " + command));
		m_Done = true;
		return;
	}
	m_Fd = ::fileno(m_Fp);
	int flags = ::fcntl(m_Fd, F_GETFL, 0);
	if (flags >= 0) ::fcntl(m_Fd, F_SETFL, flags | O_NONBLOCK);
}

BuildJob::~BuildJob()
{
	// If the caller drops us before completion, pclose blocks for the child.
	// That's acceptable — happens only when the editor itself is closing.
	if (m_Fp) ::pclose(m_Fp);
}

void BuildJob::poll()
{
	if (m_Done || !m_Fp) return;
	char buf[4096];
	for (;;)
	{
		ssize_t n = ::read(m_Fd, buf, sizeof(buf));
		if (n > 0)
		{
			m_Pending.append(buf, size_t(n));
			size_t pos = 0;
			while (true)
			{
				size_t nl = m_Pending.find('\n', pos);
				if (nl == std::string::npos) break;
				std::string line = m_Pending.substr(pos, nl - pos);
				if (!line.empty() && line.back() == '\r') line.pop_back();
				if (m_Sink) m_Sink->append_line(xstring(line));
				pos = nl + 1;
			}
			m_Pending.erase(0, pos);
			continue;
		}
		if (n == 0)
		{
			// Child closed its stdout — drain trailing partial line and reap.
			if (!m_Pending.empty())
			{
				if (m_Sink) m_Sink->append_line(xstring(m_Pending));
				m_Pending.clear();
			}
			m_ExitCode = decode_exit_status(::pclose(m_Fp));
			m_Fp = nullptr;
			m_Done = true;
			if (m_Sink)
				m_Sink->append_line(xstring("[exit code: "
					+ std::to_string(m_ExitCode) + "]"));
			return;
		}
		// n < 0
		if (errno == EAGAIN || errno == EWOULDBLOCK) return;
		if (m_Sink) m_Sink->append_line(xstring("[read error]"));
		m_ExitCode = decode_exit_status(::pclose(m_Fp));
		m_Fp = nullptr;
		m_Done = true;
		return;
	}
}
