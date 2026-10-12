--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: Phar::setStub() takes one string, or a stream and a length
--DESCRIPTION--
php's setStub() refuses on the archive first (read-only, then a data
archive), and then parses its arguments twice: quietly as the deprecated
(resource $stub, int $length), and failing that as exactly ONE string -- so
a string with a length is an ArgumentCountError, never a length. The stub is
cut after its first __HALT_COMPILER(); (in any case) and closed with " ?>\r\n",
and one without it is refused when the archive is written.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharsetstub-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
set_error_handler(function ($no, $msg) { echo "  [$no] ", rel($msg), "\n"; return true; });
class S { function __toString(): string { return "<?php echo 1; __HALT_COMPILER(); ?>"; } }
$fh = fopen('php://memory', 'w+');
fwrite($fh, "<?php echo 2; __HALT_COMPILER();");
$closed = fopen('php://memory', 'r');
fclose($closed);
$cases = [
    'string' => fn($p) => $p->setStub('<?php __HALT_COMPILER();'),
    'string, length' => fn($p) => $p->setStub('<?php __HALT_COMPILER();', 5),
    'string, null' => fn($p) => $p->setStub('<?php __HALT_COMPILER();', null),
    'nothing' => fn($p) => $p->setStub(),
    'array' => fn($p) => $p->setStub([]),
    'int' => fn($p) => $p->setStub(5),
    'null' => fn($p) => $p->setStub(null),
    'stringable' => fn($p) => $p->setStub(new S),
    'object' => fn($p) => $p->setStub(new stdClass),
    'stream' => function ($p) use ($fh) { rewind($fh); return $p->setStub($fh); },
    'stream, 10' => function ($p) use ($fh) { rewind($fh); return $p->setStub($fh, 10); },
    'stream, -1' => function ($p) use ($fh) { rewind($fh); return $p->setStub($fh, -1); },
    'stream, "30"' => function ($p) use ($fh) { rewind($fh); return $p->setStub($fh, '30'); },
    'stream, true' => function ($p) use ($fh) { rewind($fh); return $p->setStub($fh, true); },
    'stream, null' => function ($p) use ($fh) { rewind($fh); return $p->setStub($fh, null); },
    'stream, "x"' => function ($p) use ($fh) { rewind($fh); return $p->setStub($fh, 'x'); },
    'stream, 1, 2' => function ($p) use ($fh) { rewind($fh); return $p->setStub($fh, 1, 2); },
    'closed stream' => fn($p) => $p->setStub($closed),
    'three strings' => fn($p) => $p->setStub('a', 'b', 'c'),
    'no halt' => fn($p) => $p->setStub('<?php echo 3;'),
    'lower-case halt' => fn($p) => $p->setStub('<?php __halt_compiler(); junk'),
    'named' => fn($p) => $p->setStub(stub: '<?php __HALT_COMPILER();'),
    'named, length' => fn($p) => $p->setStub(stub: '<?php __HALT_COMPILER();', length: 3),
];
$i = 0;
foreach ($cases as $k => $f) {
    $p = new Phar("$d/a" . ++$i . ".phar");
    $p['x'] = 'y';
    echo "$k: ";
    try { var_dump($f($p)); echo "  stub: ", json_encode($p->getStub()), "\n"; }
    catch (Throwable $e) { echo get_class($e), ": ", rel($e->getMessage()), "\n"; }
    unset($p);
}
echo "== the archive first\n";
ini_set('phar.readonly', '1');
$p = new Phar("$d/a1.phar");
try { $p->setStub([], 1, 2); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
unset($p);
ini_set('phar.readonly', '0');
$t = new PharData("$d/t.tar");
$t['x'] = 'y';
try { $t->setStub([], 1, 2); } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
unset($t);
echo "== tar and zip phars\n";
foreach (['pt.phar.tar', 'pz.phar.zip'] as $n) {
    $p = new Phar("$d/$n");
    $p['x'] = 'y';
    foreach (['<?php echo 1;', '<?php __halt_compiler(); junk'] as $st) {
        try { var_dump($p->setStub($st)); echo "  ", json_encode($p->getStub()), "\n"; }
        catch (Throwable $e) { echo get_class($e), ": ", rel($e->getMessage()), "\n"; }
    }
    unset($p);
}
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
string: bool(true)
  stub: "<?php __HALT_COMPILER(); ?>\r\n"
string, length: ArgumentCountError: Phar::setStub() expects exactly 1 argument, 2 given
string, null: ArgumentCountError: Phar::setStub() expects exactly 1 argument, 2 given
nothing: ArgumentCountError: Phar::setStub() expects exactly 1 argument, 0 given
array: TypeError: Phar::setStub(): Argument #1 ($stub) must be of type string, array given
int: PharException: illegal stub for phar "D/a6.phar" (__HALT_COMPILER(); is missing)
null:   [8192] Phar::setStub(): Passing null to parameter #1 ($stub) of type string is deprecated
PharException: illegal stub for phar "D/a7.phar" (__HALT_COMPILER(); is missing)
stringable: bool(true)
  stub: "<?php echo 1; __HALT_COMPILER(); ?>\r\n"
object: TypeError: Phar::setStub(): Argument #1 ($stub) must be of type string, stdClass given
stream:   [8192] Calling Phar::setStub(resource $stub, int $length) is deprecated
bool(true)
  stub: "<?php echo 2; __HALT_COMPILER(); ?>\r\n"
stream, 10:   [8192] Calling Phar::setStub(resource $stub, int $length) is deprecated
PharException: illegal stub for phar "D/a11.phar" (__HALT_COMPILER(); is missing)
stream, -1:   [8192] Calling Phar::setStub(resource $stub, int $length) is deprecated
bool(true)
  stub: "<?php echo 2; __HALT_COMPILER(); ?>\r\n"
stream, "30":   [8192] Calling Phar::setStub(resource $stub, int $length) is deprecated
PharException: illegal stub for phar "D/a13.phar" (__HALT_COMPILER(); is missing)
stream, true:   [8192] Calling Phar::setStub(resource $stub, int $length) is deprecated
PharException: illegal stub for phar "D/a14.phar" (__HALT_COMPILER(); is missing)
stream, null:   [8192] Phar::setStub(): Passing null to parameter #2 ($length) of type int is deprecated
  [8192] Calling Phar::setStub(resource $stub, int $length) is deprecated
bool(true)
  stub: "<?php echo 2; __HALT_COMPILER(); ?>\r\n"
stream, "x": ArgumentCountError: Phar::setStub() expects exactly 1 argument, 2 given
stream, 1, 2: ArgumentCountError: Phar::setStub() expects exactly 1 argument, 3 given
closed stream:   [8192] Calling Phar::setStub(resource $stub, int $length) is deprecated
UnexpectedValueException: Cannot change stub, unable to read from input stream
three strings: ArgumentCountError: Phar::setStub() expects exactly 1 argument, 3 given
no halt: PharException: illegal stub for phar "D/a20.phar" (__HALT_COMPILER(); is missing)
lower-case halt: bool(true)
  stub: "<?php __halt_compiler(); ?>\r\n"
named: bool(true)
  stub: "<?php __HALT_COMPILER(); ?>\r\n"
named, length: ArgumentCountError: Phar::setStub() expects exactly 1 argument, 2 given
== the archive first
UnexpectedValueException: Cannot change stub, phar is read-only
UnexpectedValueException: A Phar stub cannot be set in a plain tar archive
== tar and zip phars
PharException: illegal stub for tar-based phar "D/pt.phar.tar"
bool(true)
  "<?php __halt_compiler(); ?>\r\n"
PharException: illegal stub for zip-based phar "D/pz.phar.zip"
bool(true)
  "<?php __halt_compiler(); ?>\r\n"
