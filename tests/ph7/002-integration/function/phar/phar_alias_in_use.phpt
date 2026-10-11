--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: an alias another open archive holds is refused while that archive is in use
--DESCRIPTION--
php counts what uses an archive: every Phar or PharData object and its clones,
every PharFileInfo, and every open entry stream (a directory handle does not
count, nor a stream already closed). An open that asks for an alias another
archive holds is refused while that archive is in use, and otherwise drops
the other archive from the run without a word and takes its alias.

Each door words the refusal its own way: an alias handed to a constructor or
to loadPhar() is `cannot be overloaded with` (asked before the file is read,
so a new archive is refused too); an alias the file STORES names the reader
(`Cannot open archive`, `Unable to add tar-based phar`, `Unable to add
zip-based phar ... with implicit alias`); setAlias() says `cannot be used for
other archives`. An archive that is already open is not asked: the alias it
is handed names it nowhere. PharData::setAlias() refuses a plain tar or zip
before any alias is weighed.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharinuse-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}

$p = new Phar("$d/a.phar"); $p['f'] = 'A'; unset($p);
$p = new Phar("$d/b.phar"); $p['g'] = 'B'; unset($p);
$p = new Phar("$d/b.phar.tar"); $p['g'] = 'B'; unset($p);
$p = new Phar("$d/b.phar.zip"); $p['g'] = 'B'; unset($p);
$p = new PharData("$d/b.tar"); $p['g'] = 'B'; unset($p);

$n = 0;
function scenario($hold, $door) {
    global $d, $n;
    $n++;
    $x = "al$n";
    copy("$d/a.phar", "$d/a$n.phar");
    foreach (['phar', 'phar.tar', 'phar.zip', 'tar'] as $ext) {
        copy("$d/b.$ext", "$d/b$n.$ext");
    }
    foreach (['phar', 'phar.tar', 'phar.zip'] as $ext) {
        $p = new Phar("$d/s$n.$ext");
        $p['g'] = 'S';
        $p->setAlias($x);
        unset($p);
    }
    $a = new Phar("$d/a$n.phar", 0, $x);
    switch ($hold) {
    case 'object': break;
    case 'clone': $c = clone $a; unset($a); break;
    case 'fileinfo': $fi = new PharFileInfo("phar://$x/f"); unset($a); break;
    case 'iterated': foreach ($a as $v) { $it = $v; break; } unset($a); break;
    case 'stream': $fp = fopen("phar://$x/f", 'r'); unset($a); break;
    case 'nothing': unset($a); break;
    case 'closed stream': $fp = fopen("phar://$x/f", 'r'); fclose($fp); unset($a); break;
    case 'dir handle': $dh = opendir("phar://$x/"); unset($a); break;
    }
    try {
        switch ($door) {
        case 'new Phar': $b = new Phar("$d/b$n.phar", 0, $x); break;
        case 'new archive': $b = new Phar("$d/new$n.phar", 0, $x); break;
        case 'tar': $b = new Phar("$d/b$n.phar.tar", 0, $x); break;
        case 'zip': $b = new Phar("$d/b$n.phar.zip", 0, $x); break;
        case 'PharData': $b = new PharData("$d/b$n.tar", 0, $x); break;
        case 'stored phar': $b = new Phar("$d/s$n.phar"); break;
        case 'stored tar': $b = new Phar("$d/s$n.phar.tar"); break;
        case 'stored zip': $b = new Phar("$d/s$n.phar.zip"); break;
        case 'loadPhar': $r = Phar::loadPhar("$d/b$n.phar", $x); break;
        case 'loadPhar stored': $r = Phar::loadPhar("$d/s$n.phar"); break;
        case 'setAlias': $b = new Phar("$d/b$n.phar"); $r = $b->setAlias($x); break;
        case 'already open': $b0 = new Phar("$d/b$n.phar"); $b = new Phar("$d/b$n.phar", 0, $x); break;
        }
        $r = isset($b) ? var_export($b->getAlias(), true) : var_export($r, true);
    } catch (Throwable $e) {
        $r = get_class($e) . ': ' . $e->getMessage();
    }
    $f = @file_get_contents("phar://$x/f");
    $g = @file_get_contents("phar://$x/g");
    echo "$hold / $door: ", str_replace($x, 'X', rel($r)),
        " -- X names ", $f !== false ? 'a' : ($g !== false ? 'b' : 'nothing'), "\n";
}

$doors = ['new Phar', 'new archive', 'tar', 'zip', 'PharData', 'stored phar',
    'stored tar', 'stored zip', 'loadPhar', 'loadPhar stored', 'setAlias', 'already open'];
foreach (['object', 'nothing'] as $hold) {
    foreach ($doors as $door) {
        scenario($hold, $door);
    }
}
foreach (['clone', 'fileinfo', 'iterated', 'stream', 'closed stream', 'dir handle'] as $hold) {
    scenario($hold, 'new Phar');
    scenario($hold, 'setAlias');
}

$p = new PharData("$d/b.tar");
try { $p->setAlias('t'); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
$p = new PharData("$d/z.zip");
$p['g'] = 'Z';
try { $p->setAlias('z'); } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
unset($p);

foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
object / new Phar: UnexpectedValueException: alias "X" is already used for archive "D/a1.phar" cannot be overloaded with "D/b1.phar" -- X names a
object / new archive: UnexpectedValueException: alias "X" is already used for archive "D/a2.phar" cannot be overloaded with "D/new2.phar" -- X names a
object / tar: UnexpectedValueException: alias "X" is already used for archive "D/a3.phar" cannot be overloaded with "D/b3.phar.tar" -- X names a
object / zip: UnexpectedValueException: alias "X" is already used for archive "D/a4.phar" cannot be overloaded with "D/b4.phar.zip" -- X names a
object / PharData: UnexpectedValueException: alias "X" is already used for archive "D/a5.phar" cannot be overloaded with "D/b5.tar" -- X names a
object / stored phar: UnexpectedValueException: Cannot open archive "D/s6.phar", alias is already in use by existing archive -- X names a
object / stored tar: UnexpectedValueException: phar error: Unable to add tar-based phar "D/s7.phar.tar", alias is already in use -- X names a
object / stored zip: UnexpectedValueException: phar error: Unable to add zip-based phar "D/s8.phar.zip" with implicit alias, alias is already in use -- X names a
object / loadPhar: PharException: alias "X" is already used for archive "D/a9.phar" cannot be overloaded with "D/b9.phar" -- X names a
object / loadPhar stored: PharException: Cannot open archive "D/s10.phar", alias is already in use by existing archive -- X names a
object / setAlias: PharException: alias "X" is already used for archive "D/a11.phar" and cannot be used for other archives -- X names a
object / already open: 'D/b12.phar' -- X names a
nothing / new Phar: 'X' -- X names b
nothing / new archive: 'X' -- X names nothing
nothing / tar: 'X' -- X names b
nothing / zip: 'X' -- X names b
nothing / PharData: 'X' -- X names b
nothing / stored phar: 'X' -- X names b
nothing / stored tar: 'X' -- X names b
nothing / stored zip: 'X' -- X names b
nothing / loadPhar: true -- X names b
nothing / loadPhar stored: true -- X names b
nothing / setAlias: 'X' -- X names b
nothing / already open: 'D/b24.phar' -- X names a
clone / new Phar: UnexpectedValueException: alias "X" is already used for archive "D/a25.phar" cannot be overloaded with "D/b25.phar" -- X names a
clone / setAlias: PharException: alias "X" is already used for archive "D/a26.phar" and cannot be used for other archives -- X names a
fileinfo / new Phar: UnexpectedValueException: alias "X" is already used for archive "D/a27.phar" cannot be overloaded with "D/b27.phar" -- X names a
fileinfo / setAlias: PharException: alias "X" is already used for archive "D/a28.phar" and cannot be used for other archives -- X names a
iterated / new Phar: UnexpectedValueException: alias "X" is already used for archive "D/a29.phar" cannot be overloaded with "D/b29.phar" -- X names a
iterated / setAlias: PharException: alias "X" is already used for archive "D/a30.phar" and cannot be used for other archives -- X names a
stream / new Phar: UnexpectedValueException: alias "X" is already used for archive "D/a31.phar" cannot be overloaded with "D/b31.phar" -- X names a
stream / setAlias: PharException: alias "X" is already used for archive "D/a32.phar" and cannot be used for other archives -- X names a
closed stream / new Phar: 'X' -- X names b
closed stream / setAlias: 'X' -- X names b
dir handle / new Phar: 'X' -- X names b
dir handle / setAlias: 'X' -- X names b
UnexpectedValueException: A Phar alias cannot be set in a plain tar archive
UnexpectedValueException: A Phar alias cannot be set in a plain zip archive
