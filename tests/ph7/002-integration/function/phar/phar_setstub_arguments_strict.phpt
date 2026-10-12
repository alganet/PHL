--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: Phar::setStub() under strict_types takes a string or a stream and an int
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
declare(strict_types=1);
$d = sys_get_temp_dir() . '/phlt-pharsetstubs-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
set_error_handler(function ($no, $msg) { echo "  [$no] ", rel($msg), "\n"; return true; });
$fh = fopen('php://memory', 'w+');
fwrite($fh, "<?php __HALT_COMPILER();");
$cases = [
    'int' => fn($p) => $p->setStub(5),
    'null' => fn($p) => $p->setStub(null),
    'stringable' => fn($p) => $p->setStub(new class { function __toString(): string { return '<?php __HALT_COMPILER();'; } }),
    'stream, 30' => function ($p) use ($fh) { rewind($fh); return $p->setStub($fh, 30); },
    'stream, "30"' => function ($p) use ($fh) { rewind($fh); return $p->setStub($fh, '30'); },
    'stream, true' => function ($p) use ($fh) { rewind($fh); return $p->setStub($fh, true); },
    'stream, null' => function ($p) use ($fh) { rewind($fh); return $p->setStub($fh, null); },
    'stream, 1.0' => function ($p) use ($fh) { rewind($fh); return $p->setStub($fh, 1.0); },
];
$i = 0;
foreach ($cases as $k => $f) {
    $p = new Phar("$d/s" . ++$i . ".phar");
    $p['x'] = 'y';
    echo "$k: ";
    try { var_dump($f($p)); echo "  stub: ", json_encode($p->getStub()), "\n"; }
    catch (Throwable $e) { echo get_class($e), ": ", rel($e->getMessage()), "\n"; }
    unset($p);
}
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
int: TypeError: Phar::setStub(): Argument #1 ($stub) must be of type string, int given
null: TypeError: Phar::setStub(): Argument #1 ($stub) must be of type string, null given
stringable: TypeError: Phar::setStub(): Argument #1 ($stub) must be of type string, class@anonymous given
stream, 30:   [8192] Calling Phar::setStub(resource $stub, int $length) is deprecated
bool(true)
  stub: "<?php __HALT_COMPILER(); ?>\r\n"
stream, "30": ArgumentCountError: Phar::setStub() expects exactly 1 argument, 2 given
stream, true: ArgumentCountError: Phar::setStub() expects exactly 1 argument, 2 given
stream, null: ArgumentCountError: Phar::setStub() expects exactly 1 argument, 2 given
stream, 1.0: ArgumentCountError: Phar::setStub() expects exactly 1 argument, 2 given
