--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
time_nanosleep() and time_sleep_until() wait, and refuse what php refuses
--FILE--
<?php
// time_nanosleep() and time_sleep_until() wait, and answer true; their refusals
// are php's own.
set_error_handler(function ($no, $str) { echo "  [$no] $str\n"; return true; });
var_dump(time_nanosleep(0, 1000));
var_dump(time_nanosleep(0, 0));
foreach ([[-1, 0], [0, -1], [0, 1000000000], [0, 999999999 + 0]] as [$s, $n]) {
    if ($n === 999999999) { continue; }
    try { var_dump(time_nanosleep($s, $n)); } catch (ValueError $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
var_dump(time_sleep_until(microtime(true) + 0.01));
var_dump(time_sleep_until(microtime(true) - 10));
foreach ([NAN, -1.0, 1e30] as $t) {
    try { time_sleep_until($t); } catch (ValueError $e) { echo $e->getMessage(), "\n"; }
}
try { time_nanosleep("a", 0); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
try { time_sleep_until("x"); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
foreach (['time_nanosleep', 'time_sleep_until'] as $fn) {
    $r = new ReflectionFunction($fn);
    echo $fn, ' ', $r->getExtensionName(), ' (', implode(', ', array_map(fn($p) => $p->getType() . ' $' . $p->getName(), $r->getParameters())), '): ', $r->getReturnType(), "\n";
}
--EXPECT--
bool(true)
bool(true)
ValueError: time_nanosleep(): Argument #1 ($seconds) must be greater than or equal to 0
ValueError: time_nanosleep(): Argument #2 ($nanoseconds) must be greater than or equal to 0
ValueError: Nanoseconds was not in the range 0 to 999 999 999 or seconds was negative
bool(true)
  [2] time_sleep_until(): Argument #1 ($timestamp) must be greater than or equal to the current time
bool(false)
time_sleep_until(): Argument #1 ($timestamp) must be between 0 and 18446744073
time_sleep_until(): Argument #1 ($timestamp) must be between 0 and 18446744073
time_sleep_until(): Argument #1 ($timestamp) must be between 0 and 18446744073
time_nanosleep(): Argument #1 ($seconds) must be of type int, string given
time_sleep_until(): Argument #1 ($timestamp) must be of type float, string given
time_nanosleep standard (int $seconds, int $nanoseconds): array|bool
time_sleep_until standard (float $timestamp): bool
