#ifndef _ARCH_TIMER_H
#define _ARCH_TIMER_H

#ifdef TARGET_CPU_386
#include <i386/timer.h>
#endif

#ifdef TARGET_CPU_AARCH64
#include <aarch64/timer.h>
#endif

#ifdef TARGET_CPU_X64
#include <x64/timer.h>
#endif

#ifdef TARGET_CPU_WASM32
#include <wasm32/timer.h>
#endif

#endif /* !_ARCH_TIMER_H */
