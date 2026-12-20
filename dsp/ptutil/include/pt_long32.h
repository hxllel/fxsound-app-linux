/*
FxSound
Copyright (C) 2025  FxSound LLC

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU Affero General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU Affero General Public License for more details.

You should have received a copy of the GNU Affero General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/
/*
 * 32-bit "long" for the DSP engine.
 *
 * The engine was written for 32-bit DSP chips and then for Windows, where long is 32 bits
 * (LLP64). It depends on that everywhere: float buffers and state memory are indexed through
 * long pointers, state structs are overlaid on float arrays, and the noise generators rely on
 * 32-bit wrap-around. On Linux/macOS x64 (LP64) long is 64 bits, which breaks all of that.
 *
 * DSP code uses pt_long32 / pt_ulong32 instead of long / unsigned long. On Windows they are
 * exactly long / unsigned long, so the Windows build is unchanged.
 */
#ifndef _PT_LONG32_H_
#define _PT_LONG32_H_

#if defined(_WIN32)
typedef long pt_long32;
typedef unsigned long pt_ulong32;
#else
#include <stdint.h>
typedef int32_t pt_long32;
typedef uint32_t pt_ulong32;
#endif

#endif /* _PT_LONG32_H_ */
