#pragma once

#include <cstdio>
#include <memory>
#include <string>

#include "output_view.h"

// Wraps a child process started via popen and drains its merged stdout/stderr
// non-blockingly. Designed to be polled from the main event loop so the UI
// stays responsive while the build runs in the background.
class BuildJob
{
public:
	BuildJob(const std::string& command, std::shared_ptr<OutputView> sink);
	~BuildJob();

	BuildJob(const BuildJob&) = delete;
	BuildJob& operator=(const BuildJob&) = delete;

	// Reads any bytes that have arrived since the previous poll(). Splits
	// complete lines into the sink. When the child closes its stdout, calls
	// pclose(), records the exit code, and flips is_done().
	void poll();

	bool is_done()    const { return m_Done; }
	int  exit_code()  const { return m_ExitCode; }

private:
	std::FILE*                      m_Fp{nullptr};
	int                             m_Fd{-1};
	std::shared_ptr<OutputView>     m_Sink;
	std::string                     m_Pending; // bytes since last newline
	bool                            m_Done{false};
	int                             m_ExitCode{0};
};
