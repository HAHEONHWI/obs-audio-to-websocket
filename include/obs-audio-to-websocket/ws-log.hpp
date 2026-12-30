#pragma once

#ifdef OBS_AUDIO_WS_STANDALONE

#include <cstdarg>
#include <cstdio>

enum { LOG_ERROR = 100, LOG_WARNING = 200, LOG_INFO = 300, LOG_DEBUG = 400 };

inline void blog(int log_level, const char *format, ...)
{
	(void)log_level;
	va_list args;
	va_start(args, format);
	std::vfprintf(stderr, format, args);
	std::fputc('\n', stderr);
	va_end(args);
}

#else

#include <obs-module.h>

#endif
