# SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
# SPDX-License-Identifier: BSD-3-Clause

# This file must support nmake.exe
# Note: nmake does not support $($(VAR)) recursive expansion.
# Per-mode CFLAGS and link rules are generated in patterns.mk.

# Platform abstraction
OBJ_SUFFIX = .obj
BIN_SUFFIX = .exe

CC = cl
TARGET = x86_64-windows-msvc

# PCRE2 via vcpkg (set VCPKG_ROOT or use default GitHub Actions path)
!IF "$(VCPKG_ROOT)" != ""
VCPKG_INSTALLED = $(VCPKG_ROOT)\installed\x64-windows-static
!ELSE
VCPKG_INSTALLED = C:\vcpkg\installed\x64-windows-static
!ENDIF
PCRE2_CFLAGS = /I "$(VCPKG_INSTALLED)\include"
PCRE2_LIBS = "$(VCPKG_INSTALLED)\lib\pcre2-8.lib"

# libxml2 via vcpkg (static; /DLIBXML_STATIC is mandatory or the compiler emits
# __imp_-prefixed dllimport references that fail to link against the static lib).
# vcpkg installs the headers under include\libxml2\libxml\*.h (the same libxml2
# subdirectory pkg-config points at on POSIX), so the include path must reach
# include\libxml2 for #include <libxml/...> to resolve.
LIBXML2_CFLAGS = /I "$(VCPKG_INSTALLED)\include\libxml2" /DLIBXML_STATIC
LIBXML2_LIBS = "$(VCPKG_INSTALLED)\lib\libxml2.lib"

# SQLite via vcpkg (static). The header sits directly in include\, which
# PCRE2_CFLAGS already puts on the search path, so only the library is named
# here -- keeping the /I out avoids a duplicate include switch on every compile.
SQLITE3_CFLAGS =
SQLITE3_LIBS = "$(VCPKG_INSTALLED)\lib\sqlite3.lib"

# libcurl via vcpkg (static; /DCURL_STATICLIB is mandatory for the same reason
# /DLIBXML_STATIC is above -- without it every libcurl entry point is emitted as
# an __imp_-prefixed dllimport reference that the static lib cannot satisfy).
# The headers sit under include\curl\, already on the search path from
# PCRE2_CFLAGS. The vcpkg port is curl[core,ssl], whose `ssl` feature
# resolves to sspi on Windows -- Schannel, so no OpenSSL is vendored and the
# extra imports are Windows system libs plus the port's own zlib.
#
# A STATIC libcurl carries none of its own dependencies, so every one it was
# built against has to be named here: secur32 (Schannel's
# InitSecurityInterfaceW), iphlpapi (if_nametoindex), plus the usual
# crypt32/normaliz/wldap32. Its zlib is $(ZLIB_LIBS) below, which ext/zlib
# links for its own sake and every mode's LDFLAGS names after $(CURL_LIBS).
CURL_CFLAGS = /DCURL_STATICLIB
CURL_LIBS = "$(VCPKG_INSTALLED)\lib\libcurl.lib" crypt32.lib normaliz.lib wldap32.lib secur32.lib iphlpapi.lib

# zlib via vcpkg (static) -- ext/zlib's backend, and the same library a static
# libcurl's content_encoding needs, which is why it was already on this link
# line before ext/zlib existed. The header sits directly in include\, already on
# the search path from PCRE2_CFLAGS above, so only the library is named here.
# The port's output name is not stable across vcpkg versions -- older trees ship
# zlib.lib, later ones zs.lib, and zlib 1.4 (vcpkg, Nov 2026) libzs.lib -- so
# pick whichever is actually installed rather than guessing.
ZLIB_CFLAGS =
!IF EXIST("$(VCPKG_INSTALLED)\lib\zlib.lib")
ZLIB_LIBS = "$(VCPKG_INSTALLED)\lib\zlib.lib"
!ELSEIF EXIST("$(VCPKG_INSTALLED)\lib\libzs.lib")
ZLIB_LIBS = "$(VCPKG_INSTALLED)\lib\libzs.lib"
!ELSE
ZLIB_LIBS = "$(VCPKG_INSTALLED)\lib\zs.lib"
!ENDIF

# OpenSSL via vcpkg (static) -- ext/openssl's backend. Both halves are named,
# libcrypto for every openssl_* function and libssl for the TLS a stream
# negotiates, exactly as php's own extension links them. A STATIC OpenSSL
# carries none of its own dependencies either, so the Windows libraries its
# providers call have to be spelled out here: crypt32 (the system certificate
# store CAPI reads) is already on the libcurl line above, and ws2_32/advapi32
# are on every mode's link line -- what is left is user32/gdi32, which
# OpenSSL's RAND and UI providers reference.
#
# This is a SECOND crypto stack in the same binary: the vcpkg libcurl above is
# built against Schannel, so ext/curl's TLS and ext/openssl's do not share an
# implementation on Windows. php's own Windows build has the same split.
OPENSSL_CFLAGS =
OPENSSL_LIBS = "$(VCPKG_INSTALLED)\lib\libssl.lib" "$(VCPKG_INSTALLED)\lib\libcrypto.lib" user32.lib gdi32.lib

# Base flags shared by all modes.
# /wd4127 (constant conditional) and /wd4702 (unreachable code) are noisy MSVC
# warnings that this SQLite/PH7-lineage code triggers legitimately (parameterized
# macros with constant args; branches an aggressive optimizer proves dead). Newer
# MSVC toolsets flag them under /WX where older ones did not; disable them the way
# SQLite itself does, rather than distort the extracted VM code.
BASE_CFLAGS = /nologo /I src /I src/sx /I src/ph7 /W4 /WX /wd4127 /wd4702

# Per-mode CFLAGS (used by patterns.mk generated rules)
full_CFLAGS = $(BASE_CFLAGS) /Ox $(full_DEFINES:-=/) $(full_EXTRA_CFLAGS) /Fd$(BUILD_DIR:/=\)\ph7.pdb
tiny_CFLAGS = $(BASE_CFLAGS) /Os $(tiny_DEFINES:-=/) $(tiny_EXTRA_CFLAGS) /Fd$(BUILD_DIR:/=\)\ph7.pdb
coverage_CFLAGS = $(BASE_CFLAGS) /Od /Zi $(coverage_DEFINES:-=/) $(coverage_EXTRA_CFLAGS) /DPH7_DEBUG /Fd$(BUILD_DIR:/=\)\coverage\ph7-coverage.pdb

# Per-mode LDFLAGS (used by patterns.mk generated link rules)
# bcrypt.lib provides BCryptGenRandom, used by SyOSCSPRNG in src/sx/sxrand.c.
# /STACK: the 8 MB main-thread stack Linux and macOS give by default (MSVC links 1 MB).
# The parser and compiler refuse a too-deep expression when the stack floor nears, so
# the depth that refusal lands at, and whether a deep script overflows first, follows
# this number; php.exe links /stack:67108864 for the same reason.
full_LDFLAGS = /nologo /link advapi32.lib bcrypt.lib ws2_32.lib $(PCRE2_LIBS) $(LIBXML2_LIBS) $(SQLITE3_LIBS) $(CURL_LIBS) $(ZLIB_LIBS) $(OPENSSL_LIBS) /STACK:8388608 /subsystem:console /entry:mainCRTStartup
tiny_LDFLAGS = /nologo /link advapi32.lib bcrypt.lib /STACK:8388608 /subsystem:console /entry:mainCRTStartup
coverage_LDFLAGS = /nologo /link advapi32.lib bcrypt.lib dbghelp.lib ws2_32.lib $(PCRE2_LIBS) $(LIBXML2_LIBS) $(SQLITE3_LIBS) $(CURL_LIBS) $(ZLIB_LIBS) $(OPENSSL_LIBS) /STACK:8388608 /subsystem:console /entry:mainCRTStartup

LDFLAGS = $(full_LDFLAGS)

PHP_BIN = php$(BIN_SUFFIX)

# Optional test-shard selector (e.g. SHARD=2/4); empty = run all tests.
# Lets CI fan a slow run (coverage) across parallel workers.
!IFNDEF SHARD
SHARD =
!ENDIF
!IF "$(SHARD)" != ""
SHARD_FLAG = --shard $(SHARD)
!ELSE
SHARD_FLAG =
!ENDIF

# Coverage collection wrappers for the test recipes. OpenCppCoverage instruments
# at runtime, so it must wrap each test run; it exports one cobertura XML per
# phase that coverage-report later converts. Empty outside MODE=coverage.
!IF "$(MODE)" == "coverage"
OCC = OpenCppCoverage.exe --quiet --sources "$(MAKEDIR)\src" --excluded_sources "$(MAKEDIR)\src\minidump.h"
COVERAGE_RUN_SMOKE = $(OCC) --export_type cobertura:$(BUILD_DIR)/coverage/smoke.xml --
COVERAGE_RUN_INTEGRATION = $(OCC) --cover_children --export_type cobertura:$(BUILD_DIR)/coverage/integration.xml --
!ELSE
COVERAGE_RUN_SMOKE =
COVERAGE_RUN_INTEGRATION =
!ENDIF

# NOTE: The $(PHL_BIN) rule and patterns are provided by patterns.mk
# to avoid complex IF selections and nested macro expansions in NMake.

$(BUILD_DIR)-clean:
	-@rd /s /q $(BUILD_DIR:/=\) 2>nul

# COVERAGE
# --------
# coverage-report only *arranges* data already gathered by `make MODE=coverage
# test*` (which exports a cobertura XML per phase via the OpenCppCoverage
# wrappers above). It converts whichever phase XML(s) exist -- a full run or a
# single shard -- to lcov; the converter skips a missing input.

$(BUILD_DIR)/coverage/coverage.info: .ALWAYS
	@"$(PHL_BIN)" \
		"build-aux/cobertura_xml_to_lcov_info.php" \
		"$(BUILD_DIR)/coverage/smoke.xml" \
		"$(BUILD_DIR)/coverage/integration.xml" \
		> "$(BUILD_DIR)/coverage/coverage.info"
	@"$(PHL_BIN)" \
		"build-aux/lcov_info_to_text.php" \
		"$(BUILD_DIR)/coverage/coverage.info"
