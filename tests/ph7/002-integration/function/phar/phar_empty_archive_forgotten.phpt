--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: an archive with no entries is forgotten when its last user lets it go
--DESCRIPTION--
php forgets an open archive whose manifest is empty the moment its last
object (or clone) goes away: a new archive never written, or one whose
entries were all deleted. A url read then finds no archive by that name --
"invalid url or non-existent phar" -- or reads the file again, and a phar
with no entries on disk is refused as one. While a user holds it, the
archive answers as open.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharempty-' . getmypid();
@mkdir($d);
function m($s) {
    global $d;
    return strtr(str_replace([$d, strtr($d, '\\', '/')], 'D', $s), '\\', '/');
}
function r($label, $url) {
    error_clear_last();
    $v = @file_get_contents($url);
    echo "$label: ", var_export($v, true), ' ', m(error_get_last()['message'] ?? '-'), "\n";
}
function c($label, $fn) {
    try {
        $o = $fn();
        echo "$label: ", get_class($o), ' ', count($o), "\n";
    } catch (Throwable $e) {
        echo "$label: ", get_class($e), ': ', m($e->getMessage()), "\n";
    }
}
$a = new PharData("$d/b.phartar");
r('new, held', "phar://$d/b.phartar/a");
unset($a);
r('new, let go', "phar://$d/b.phartar/a");
c('...constructed again', fn() => new PharData("$d/b.phartar"));

$a = new Phar("$d/k.phar");
$b = clone $a;
unset($a);
r('a clone still holds it', "phar://$d/k.phar/a");
unset($b);
r('the clone let go', "phar://$d/k.phar/a");

$a = new Phar("$d/w.phar");
$a['x'] = 'X';
unset($a);
r('written', "phar://$d/w.phar/x");
$a = new Phar("$d/w.phar");
unset($a['x']);
unset($a);
r('emptied and let go', "phar://$d/w.phar/x");
c('...constructed again', fn() => new Phar("$d/w.phar"));

$a = new Phar("$d/s.phar");
$a->setStub('<?php __HALT_COMPILER();');
unset($a);
r('only a stub', "phar://$d/s.phar/x");

unlink("$d/w.phar");
unlink("$d/s.phar");
rmdir($d);
?>
--EXPECT--
new, held: false file_get_contents(phar://D/b.phartar/a): Failed to open stream: phar error: "a" is not a file in phar "D/b.phartar"
new, let go: false file_get_contents(phar://D/b.phartar/a): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/b.phartar/a"
...constructed again: PharData 0
a clone still holds it: false file_get_contents(phar://D/k.phar/a): Failed to open stream: phar error: "a" is not a file in phar "D/k.phar"
the clone let go: false file_get_contents(phar://D/k.phar/a): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/k.phar/a"
written: 'X' -
emptied and let go: false file_get_contents(phar://D/w.phar/x): Failed to open stream: in phar "D/w.phar", manifest claims to have zero entries.  Phars must have at least 1 entry
...constructed again: UnexpectedValueException: in phar "D/w.phar", manifest claims to have zero entries.  Phars must have at least 1 entry
only a stub: false file_get_contents(phar://D/s.phar/x): Failed to open stream: in phar "D/s.phar", manifest claims to have zero entries.  Phars must have at least 1 entry
