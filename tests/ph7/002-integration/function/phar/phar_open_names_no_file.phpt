--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a read open of a name that is no file says what php says
--DESCRIPTION--
php's url parser normalizes the entry name before the opener sees it, so the
refusal names `sub` for `sub//` and `sub/.`, and a name that normalizes to
nothing -- the archive's root, `/.`, `/..` -- is the entry lookup's own
sentence, `file "" ... must not be empty`. SplFileObject asks the stat of the
wrapper that owns the name before it opens anything, so an archive's root and
its directories are directories there (and a userland wrapper's url_stat is
asked, quietly); and the open's failure is the wrapper's own reason under the
url as it was written, the same text fopen() warns with.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharopen-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
$p = new PharData("$d/a.tar"); $p['x.txt'] = 'hi'; $p['sub/y.txt'] = 'yo'; unset($p);
$p = new Phar("$d/a.phar"); $p['x.txt'] = 'hi'; $p['sub/y.txt'] = 'yo'; unset($p);
$p = new PharData("$d/a.zip"); $p['x.txt'] = 'hi'; unset($p);

foreach (['a.tar', 'a.phar', 'a.zip'] as $f) {
    echo "== $f\n";
    foreach (['', '/', '//', '/.', '/./', '/..', '/sub', '/sub/', '/sub//', '/sub/.', '/nope',
              '/./x.txt', '/sub/../x.txt', '/x.txt/'] as $s) {
        $u = "phar://$d/$f$s";
        $h = @fopen($u, 'r');
        echo "$s: ", $h ? 'read ' . fread($h, 10) : rel(error_get_last()['message']), "\n";
        error_clear_last();
        if ($h) fclose($h);
        $r = @file_get_contents($u);
        if ($r === false) echo "  ", rel(error_get_last()['message']), "\n";
        error_clear_last();
        try {
            $o = new SplFileObject($u);
            echo "  SplFileObject: ", $o->fgets(), "\n";
            unset($o);
        } catch (Throwable $e) {
            echo "  ", get_class($e), ": ", rel($e->getMessage()), "\n";
        }
    }
}

class W {
    public $context;
    static $log = [];
    function url_stat($p, $f) {
        self::$log[] = "stat $p $f";
        if (str_ends_with($p, 'dir')) return ['mode' => 040755];
        if (str_ends_with($p, 'file')) return ['mode' => 0100644];
        return false;
    }
    function stream_open($p, $m, $o, &$op) { self::$log[] = "open $p $m"; return str_ends_with($p, 'file'); }
    function stream_read($n) { return ''; }
    function stream_eof() { return true; }
    function stream_stat() { return []; }
}
stream_wrapper_register('ww', 'W');
echo "== userland\n";
foreach (['ww://dir', 'ww://file', 'ww://none'] as $u) {
    try { new SplFileObject($u); echo "$u: opened\n"; }
    catch (Throwable $e) { echo "$u: ", get_class($e), ": ", $e->getMessage(), "\n"; }
    echo "  ", implode(' | ', W::$log), "\n";
    W::$log = [];
}

foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
== a.tar
: fopen(phar://D/a.tar): Failed to open stream: phar error: file "" in phar "D/a.tar" must not be empty
  file_get_contents(phar://D/a.tar): Failed to open stream: phar error: file "" in phar "D/a.tar" must not be empty
  LogicException: Cannot use SplFileObject with directories
/: fopen(phar://D/a.tar/): Failed to open stream: phar error: file "" in phar "D/a.tar" must not be empty
  file_get_contents(phar://D/a.tar/): Failed to open stream: phar error: file "" in phar "D/a.tar" must not be empty
  LogicException: Cannot use SplFileObject with directories
//: fopen(phar://D/a.tar//): Failed to open stream: phar error: file "" in phar "D/a.tar" must not be empty
  file_get_contents(phar://D/a.tar//): Failed to open stream: phar error: file "" in phar "D/a.tar" must not be empty
  LogicException: Cannot use SplFileObject with directories
/.: fopen(phar://D/a.tar/.): Failed to open stream: phar error: file "" in phar "D/a.tar" must not be empty
  file_get_contents(phar://D/a.tar/.): Failed to open stream: phar error: file "" in phar "D/a.tar" must not be empty
  LogicException: Cannot use SplFileObject with directories
/./: fopen(phar://D/a.tar/./): Failed to open stream: phar error: file "" in phar "D/a.tar" must not be empty
  file_get_contents(phar://D/a.tar/./): Failed to open stream: phar error: file "" in phar "D/a.tar" must not be empty
  LogicException: Cannot use SplFileObject with directories
/..: fopen(phar://D/a.tar/..): Failed to open stream: phar error: file "" in phar "D/a.tar" must not be empty
  file_get_contents(phar://D/a.tar/..): Failed to open stream: phar error: file "" in phar "D/a.tar" must not be empty
  LogicException: Cannot use SplFileObject with directories
/sub: fopen(phar://D/a.tar/sub): Failed to open stream: phar error: "sub" is not a file in phar "D/a.tar"
  file_get_contents(phar://D/a.tar/sub): Failed to open stream: phar error: "sub" is not a file in phar "D/a.tar"
  LogicException: Cannot use SplFileObject with directories
/sub/: fopen(phar://D/a.tar/sub/): Failed to open stream: phar error: "sub" is not a file in phar "D/a.tar"
  file_get_contents(phar://D/a.tar/sub/): Failed to open stream: phar error: "sub" is not a file in phar "D/a.tar"
  LogicException: Cannot use SplFileObject with directories
/sub//: fopen(phar://D/a.tar/sub//): Failed to open stream: phar error: "sub" is not a file in phar "D/a.tar"
  file_get_contents(phar://D/a.tar/sub//): Failed to open stream: phar error: "sub" is not a file in phar "D/a.tar"
  LogicException: Cannot use SplFileObject with directories
/sub/.: fopen(phar://D/a.tar/sub/.): Failed to open stream: phar error: "sub" is not a file in phar "D/a.tar"
  file_get_contents(phar://D/a.tar/sub/.): Failed to open stream: phar error: "sub" is not a file in phar "D/a.tar"
  LogicException: Cannot use SplFileObject with directories
/nope: fopen(phar://D/a.tar/nope): Failed to open stream: phar error: "nope" is not a file in phar "D/a.tar"
  file_get_contents(phar://D/a.tar/nope): Failed to open stream: phar error: "nope" is not a file in phar "D/a.tar"
  RuntimeException: SplFileObject::__construct(phar://D/a.tar/nope): Failed to open stream: phar error: "nope" is not a file in phar "D/a.tar"
/./x.txt: read hi
  SplFileObject: hi
/sub/../x.txt: read hi
  SplFileObject: hi
/x.txt/: read hi
  SplFileObject: hi
== a.phar
: fopen(phar://D/a.phar): Failed to open stream: phar error: file "" in phar "D/a.phar" must not be empty
  file_get_contents(phar://D/a.phar): Failed to open stream: phar error: file "" in phar "D/a.phar" must not be empty
  LogicException: Cannot use SplFileObject with directories
/: fopen(phar://D/a.phar/): Failed to open stream: phar error: file "" in phar "D/a.phar" must not be empty
  file_get_contents(phar://D/a.phar/): Failed to open stream: phar error: file "" in phar "D/a.phar" must not be empty
  LogicException: Cannot use SplFileObject with directories
//: fopen(phar://D/a.phar//): Failed to open stream: phar error: file "" in phar "D/a.phar" must not be empty
  file_get_contents(phar://D/a.phar//): Failed to open stream: phar error: file "" in phar "D/a.phar" must not be empty
  LogicException: Cannot use SplFileObject with directories
/.: fopen(phar://D/a.phar/.): Failed to open stream: phar error: file "" in phar "D/a.phar" must not be empty
  file_get_contents(phar://D/a.phar/.): Failed to open stream: phar error: file "" in phar "D/a.phar" must not be empty
  LogicException: Cannot use SplFileObject with directories
/./: fopen(phar://D/a.phar/./): Failed to open stream: phar error: file "" in phar "D/a.phar" must not be empty
  file_get_contents(phar://D/a.phar/./): Failed to open stream: phar error: file "" in phar "D/a.phar" must not be empty
  LogicException: Cannot use SplFileObject with directories
/..: fopen(phar://D/a.phar/..): Failed to open stream: phar error: file "" in phar "D/a.phar" must not be empty
  file_get_contents(phar://D/a.phar/..): Failed to open stream: phar error: file "" in phar "D/a.phar" must not be empty
  LogicException: Cannot use SplFileObject with directories
/sub: fopen(phar://D/a.phar/sub): Failed to open stream: phar error: "sub" is not a file in phar "D/a.phar"
  file_get_contents(phar://D/a.phar/sub): Failed to open stream: phar error: "sub" is not a file in phar "D/a.phar"
  LogicException: Cannot use SplFileObject with directories
/sub/: fopen(phar://D/a.phar/sub/): Failed to open stream: phar error: "sub" is not a file in phar "D/a.phar"
  file_get_contents(phar://D/a.phar/sub/): Failed to open stream: phar error: "sub" is not a file in phar "D/a.phar"
  LogicException: Cannot use SplFileObject with directories
/sub//: fopen(phar://D/a.phar/sub//): Failed to open stream: phar error: "sub" is not a file in phar "D/a.phar"
  file_get_contents(phar://D/a.phar/sub//): Failed to open stream: phar error: "sub" is not a file in phar "D/a.phar"
  LogicException: Cannot use SplFileObject with directories
/sub/.: fopen(phar://D/a.phar/sub/.): Failed to open stream: phar error: "sub" is not a file in phar "D/a.phar"
  file_get_contents(phar://D/a.phar/sub/.): Failed to open stream: phar error: "sub" is not a file in phar "D/a.phar"
  LogicException: Cannot use SplFileObject with directories
/nope: fopen(phar://D/a.phar/nope): Failed to open stream: phar error: "nope" is not a file in phar "D/a.phar"
  file_get_contents(phar://D/a.phar/nope): Failed to open stream: phar error: "nope" is not a file in phar "D/a.phar"
  RuntimeException: SplFileObject::__construct(phar://D/a.phar/nope): Failed to open stream: phar error: "nope" is not a file in phar "D/a.phar"
/./x.txt: read hi
  SplFileObject: hi
/sub/../x.txt: read hi
  SplFileObject: hi
/x.txt/: read hi
  SplFileObject: hi
== a.zip
: fopen(phar://D/a.zip): Failed to open stream: phar error: file "" in phar "D/a.zip" must not be empty
  file_get_contents(phar://D/a.zip): Failed to open stream: phar error: file "" in phar "D/a.zip" must not be empty
  LogicException: Cannot use SplFileObject with directories
/: fopen(phar://D/a.zip/): Failed to open stream: phar error: file "" in phar "D/a.zip" must not be empty
  file_get_contents(phar://D/a.zip/): Failed to open stream: phar error: file "" in phar "D/a.zip" must not be empty
  LogicException: Cannot use SplFileObject with directories
//: fopen(phar://D/a.zip//): Failed to open stream: phar error: file "" in phar "D/a.zip" must not be empty
  file_get_contents(phar://D/a.zip//): Failed to open stream: phar error: file "" in phar "D/a.zip" must not be empty
  LogicException: Cannot use SplFileObject with directories
/.: fopen(phar://D/a.zip/.): Failed to open stream: phar error: file "" in phar "D/a.zip" must not be empty
  file_get_contents(phar://D/a.zip/.): Failed to open stream: phar error: file "" in phar "D/a.zip" must not be empty
  LogicException: Cannot use SplFileObject with directories
/./: fopen(phar://D/a.zip/./): Failed to open stream: phar error: file "" in phar "D/a.zip" must not be empty
  file_get_contents(phar://D/a.zip/./): Failed to open stream: phar error: file "" in phar "D/a.zip" must not be empty
  LogicException: Cannot use SplFileObject with directories
/..: fopen(phar://D/a.zip/..): Failed to open stream: phar error: file "" in phar "D/a.zip" must not be empty
  file_get_contents(phar://D/a.zip/..): Failed to open stream: phar error: file "" in phar "D/a.zip" must not be empty
  LogicException: Cannot use SplFileObject with directories
/sub: fopen(phar://D/a.zip/sub): Failed to open stream: phar error: "sub" is not a file in phar "D/a.zip"
  file_get_contents(phar://D/a.zip/sub): Failed to open stream: phar error: "sub" is not a file in phar "D/a.zip"
  RuntimeException: SplFileObject::__construct(phar://D/a.zip/sub): Failed to open stream: phar error: "sub" is not a file in phar "D/a.zip"
/sub/: fopen(phar://D/a.zip/sub/): Failed to open stream: phar error: "sub" is not a file in phar "D/a.zip"
  file_get_contents(phar://D/a.zip/sub/): Failed to open stream: phar error: "sub" is not a file in phar "D/a.zip"
  RuntimeException: SplFileObject::__construct(phar://D/a.zip/sub/): Failed to open stream: phar error: "sub" is not a file in phar "D/a.zip"
/sub//: fopen(phar://D/a.zip/sub//): Failed to open stream: phar error: "sub" is not a file in phar "D/a.zip"
  file_get_contents(phar://D/a.zip/sub//): Failed to open stream: phar error: "sub" is not a file in phar "D/a.zip"
  RuntimeException: SplFileObject::__construct(phar://D/a.zip/sub//): Failed to open stream: phar error: "sub" is not a file in phar "D/a.zip"
/sub/.: fopen(phar://D/a.zip/sub/.): Failed to open stream: phar error: "sub" is not a file in phar "D/a.zip"
  file_get_contents(phar://D/a.zip/sub/.): Failed to open stream: phar error: "sub" is not a file in phar "D/a.zip"
  RuntimeException: SplFileObject::__construct(phar://D/a.zip/sub/.): Failed to open stream: phar error: "sub" is not a file in phar "D/a.zip"
/nope: fopen(phar://D/a.zip/nope): Failed to open stream: phar error: "nope" is not a file in phar "D/a.zip"
  file_get_contents(phar://D/a.zip/nope): Failed to open stream: phar error: "nope" is not a file in phar "D/a.zip"
  RuntimeException: SplFileObject::__construct(phar://D/a.zip/nope): Failed to open stream: phar error: "nope" is not a file in phar "D/a.zip"
/./x.txt: read hi
  SplFileObject: hi
/sub/../x.txt: read hi
  SplFileObject: hi
/x.txt/: read hi
  SplFileObject: hi
== userland
ww://dir: LogicException: Cannot use SplFileObject with directories
  stat ww://dir 6
ww://file: opened
  stat ww://file 6 | open ww://file r
ww://none: RuntimeException: SplFileObject::__construct(ww://none): Failed to open stream: "W::stream_open" call failed
  stat ww://none 6 | open ww://none r
