--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/uri's credential parameters are #[\SensitiveParameter], as php declares them
--DESCRIPTION--
php declares Uri\Rfc3986\Uri::withUserInfo()'s $userinfo and
Uri\WhatWg\Url::withPassword()'s $password `#[\SensitiveParameter]`: a trace
taken through them shows a SensitiveParameterValue, and reflection lists the
attribute. Here only internal FUNCTIONS could declare one, so the userinfo a
refused call carried was written into the exception's trace.
--INI--
zend.exception_ignore_args=0
--FILE--
<?php
function args($e) { return implode(',', array_map(fn($a) => is_object($a) ? get_class($a) : var_export($a, true), $e->getTrace()[0]['args'] ?? [])); }
$u = Uri\Rfc3986\Uri::parse('http://a.b/');
try { $u->withUserInfo("bad\x00secret"); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), " [", args($e), "]\n"; }
$w = Uri\WhatWg\Url::parse('http://a.b/');
try { $w->withPassword("bad\x00secret"); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), " [", args($e), "]\n"; }
try { $w->withUsername("bad\x00name"); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), " [", args($e), "]\n"; }
foreach ([['Uri\Rfc3986\Uri', 'withUserInfo'], ['Uri\WhatWg\Url', 'withPassword'], ['Uri\WhatWg\Url', 'withUsername'], ['Uri\Rfc3986\Uri', 'withPath']] as [$c, $m]) {
  $p = (new ReflectionMethod($c, $m))->getParameters()[0];
  echo "$c::$m \$", $p->getName(), " attrs=", implode(',', array_map(fn($a) => $a->getName(), $p->getAttributes())), "\n";
}
function trace() { return debug_backtrace(); }

--EXPECT--
Uri\InvalidUriException: The specified userinfo is malformed [SensitiveParameterValue]
Uri\Rfc3986\Uri::withUserInfo $userinfo attrs=SensitiveParameter
Uri\WhatWg\Url::withPassword $password attrs=SensitiveParameter
Uri\WhatWg\Url::withUsername $username attrs=
Uri\Rfc3986\Uri::withPath $path attrs=
