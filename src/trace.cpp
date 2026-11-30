#include "rwzfs/trace.h"

#if defined(RWZFS_TRACE)

#include <cstdio>
#include <cstdlib>
#include <mutex>

namespace rwz::trace {

namespace {

std::FILE* sink()
{
	// Opened once. The file is the host's, not the archive's: this is
	// written with the C runtime directly.
	static std::FILE* out = [] {
		const char* path = std::getenv("RWZFS_TRACE_FILE");
		std::FILE* file = path != nullptr ? std::fopen(path, "w") : nullptr;
		return file != nullptr ? file : stderr;
	}();
	return out;
}

std::mutex& sink_mutex()
{
	static std::mutex mutex;
	return mutex;
}

} // namespace

void emit(const char* call, const char* args, long long result, int error)
{
	const std::scoped_lock lock(sink_mutex());
	std::FILE* out = sink();
	std::fprintf(out, "%s %s -> %lld", call, args, result);
	if (error != 0) {
		std::fprintf(out, " errno=%d", error);
	}
	std::fputc('\n', out);
}

void emit_event(const char* name, const char* args)
{
	const std::scoped_lock lock(sink_mutex());
	std::fprintf(sink(), "event %s %s\n", name, args);
}

} // namespace rwz::trace

#endif // defined(RWZFS_TRACE)
