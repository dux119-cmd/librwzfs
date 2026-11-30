#pragma once

// Call tracing for the rwz wrappers. One line per traced call: the call, its
// arguments, the result, and errno when the call failed. Enabled by cmake
// -DRWZFS_TRACE=ON; when it is off, RWZ_TRACE_CALL is the bare expression, so
// the trace arguments are never evaluated and the cost is zero. Output goes to
// the file named by RWZFS_TRACE_FILE (environment variable), or to stderr when
// that is unset.
//
// Usage, at the return of a wrapper (the call name is the enclosing function,
// from __func__):
//   return RWZ_TRACE_CALL(open_untraced(path, flags), "%s flags=0x%x", path,
//   flags);

#if defined(RWZFS_TRACE)

#include <cerrno>
#include <cstdio>
#include <system_error>
#include <type_traits>
#include <utility>

namespace rwz::trace {

// Writes one trace line. Defined in trace.cpp.
void emit(const char* call, const char* args, long long result, int error);

// Runs the call, records it with its arguments (formatted with the printf-style
// fmt), and returns the result unchanged. An integer result is recorded as its
// value, and fails when negative. A pointer result is recorded as 1 (it exists)
// or 0 (null), and fails when null.
template <class Call, class... Args>
auto call(const char* name, Call&& f, const char* fmt, Args... args)
{
	const auto result = f();
	// if constexpr: only the branch for the result's own type is compiled
	// (a pointer is not compared with 0).
	bool failed        = false;
	long long recorded = 0;
	if constexpr (std::is_pointer_v<decltype(result)>) {
		failed   = result == nullptr;
		recorded = failed ? 0 : 1;
	} else {
		failed   = result < 0;
		recorded = static_cast<long long>(result);
	}
	const int error = failed ? errno : 0; // read before anything else can
	                                      // change errno
	char text[256];
	std::snprintf(text, sizeof(text), fmt, args...);
	emit(name, text, recorded, error);
	return result;
}

// The same for a call that reports failure through an error_code
// (std::filesystem style). The recorded error is the error_code's value. A void
// result is recorded as 0.
template <class Call, class... Args>
auto call_ec(const char* name, const std::error_code& ec, Call&& f,
             const char* fmt, Args... args)
{
	using result_type = std::invoke_result_t<Call>;
	char text[256];
	if constexpr (std::is_void_v<result_type>) {
		f();
		std::snprintf(text, sizeof(text), fmt, args...);
		emit(name, text, 0, ec.value());
	} else {
		const auto result        = f();
		const long long recorded = static_cast<long long>(result);
		std::snprintf(text, sizeof(text), fmt, args...);
		emit(name, text, recorded, ec.value());
		return result;
	}
}

// Records an event that has no result (a mount, an unmount). Written as: event
// <name> <args>.
void emit_event(const char* name, const char* args);

template <class... Args>
void event(const char* name, const char* fmt, Args... args)
{
	char text[256];
	std::snprintf(text, sizeof(text), fmt, args...);
	emit_event(name, text);
}

} // namespace rwz::trace

#define RWZ_TRACE_EVENT(name, fmt, ...) \
	::rwz::trace::event(name, fmt, __VA_ARGS__)
#define RWZ_TRACE_CALL(expr, ...) \
	::rwz::trace::call(__func__, [&] { return (expr); }, __VA_ARGS__)
#define RWZ_TRACE_CALL_EC(ec, expr, ...) \
	::rwz::trace::call_ec(__func__, ec, [&] { return (expr); }, __VA_ARGS__)

#else

#define RWZ_TRACE_EVENT(name, fmt, ...)  ((void)0)
#define RWZ_TRACE_CALL(expr, ...)        (expr)
#define RWZ_TRACE_CALL_EC(ec, expr, ...) (expr)

#endif
