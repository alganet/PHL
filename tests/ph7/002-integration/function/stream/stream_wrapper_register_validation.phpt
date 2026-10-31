--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
stream_wrapper_register() validates its class and its protocol
--FILE--
<?php
/* stream_wrapper_register() takes any class-like name -- class, interface,
 * abstract class, enum, an autoloaded one -- and refuses one that does not
 * resolve with php's TypeError. A protocol is letters, digits, `+`, `-` and
 * `.`; anything else is php's `Invalid protocol scheme specified` warning
 * naming the class as declared, and an empty protocol registers. */
set_error_handler(function ($n, $s) { echo "  ERR[$n] $s\n"; return true; });
spl_autoload_register(function ($c) { echo "[autoload $c]"; if ($c === 'Lazy') { eval('class Lazy {}'); } });
class Plain {}
interface Iface {}
abstract class Abs {}
enum En {}
foreach ([['p1', 'Plain'], ['p2', 'iface'], ['p3', 'Abs'], ['p4', 'En'], ['p5', 'Lazy'], ['p6', 'Missing'],
          ['b@d', 'plain'], ['x_y', 'Plain'], ['sp ace', 'Plain'], ["\u{fc}", 'Plain'], ['a+b-c.9', 'Plain'], ['', 'Plain']] as [$s, $c]) {
  echo json_encode($s), " ", $c, ": ";
  try {
    $r = stream_wrapper_register($s, $c);
    var_dump($r);
    if ($r) stream_wrapper_unregister($s);
  } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
}
echo "done\n";
--EXPECT--
"p1" Plain: bool(true)
"p2" iface: bool(true)
"p3" Abs: bool(true)
"p4" En: bool(true)
"p5" Lazy: [autoload Lazy]bool(true)
"p6" Missing: [autoload Missing]TypeError: stream_wrapper_register(): Argument #2 ($class) must be a valid class name, Missing given
"b@d" plain:   ERR[2] stream_wrapper_register(): Invalid protocol scheme specified. Unable to register wrapper class Plain to b@d://
bool(false)
"x_y" Plain:   ERR[2] stream_wrapper_register(): Invalid protocol scheme specified. Unable to register wrapper class Plain to x_y://
bool(false)
"sp ace" Plain:   ERR[2] stream_wrapper_register(): Invalid protocol scheme specified. Unable to register wrapper class Plain to sp ace://
bool(false)
"\u00fc" Plain:   ERR[2] stream_wrapper_register(): Invalid protocol scheme specified. Unable to register wrapper class Plain to ü://
bool(false)
"a+b-c.9" Plain: bool(true)
"" Plain: bool(true)
done
