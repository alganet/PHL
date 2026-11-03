--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
setlocale() under strict_types accepts only a string, an array or null
--FILE--
<?php
declare(strict_types=1);
$o = new class { function __toString() { return 'C'; } };
foreach ([1, 1.5, true, null, $o, ['C'], 'C'] as $v) {
    try { var_dump(is_string(setlocale(LC_ALL, $v))); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
}
try { setlocale(LC_ALL, 'C', 0); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
try { call_user_func('setlocale', LC_ALL, 0); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
--EXPECT--
setlocale(): Argument #2 ($locales) must be of type array|string|null, int given
setlocale(): Argument #2 ($locales) must be of type array|string|null, float given
setlocale(): Argument #2 ($locales) must be of type array|string|null, true given
bool(true)
setlocale(): Argument #2 ($locales) must be of type array|string|null, class@anonymous given
bool(true)
bool(true)
setlocale(): Argument #3 must be of type array|string|null, int given
setlocale(): Argument #2 ($locales) must be of type array|string|null, int given
