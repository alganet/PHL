--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: unlinkArchive() refuses an archive still in use, and forgets the one it removes
--DESCRIPTION--
php refuses to unlink an archive while anything uses it -- a Phar or PharData
object or its clone, a PharFileInfo, an open entry stream -- and lets a
directory handle, a closed stream or the info object of a directory only
the entry names imply go. Code included through a phar:// url
may not unlink the archive it runs from, though the include itself no longer
holds it: php closes an included file once it is compiled. An archive it does
unlink leaves the run with its file, so its alias is free again, a second
unlink finds nothing, and the same name later creates a new, empty archive.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharunlink-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
function make($name, $alias = null) {
    global $d;
    $p = new Phar("$d/$name", 0, $alias);
    $p['x.txt'] = 'x';
    $p['sub/y.txt'] = 'y';
    $p['in.php'] = '<?php try { var_dump(Phar::unlinkArchive($GLOBALS["target"] ?? Phar::running(false))); }'
        . ' catch (Throwable $e) { echo get_class($e), ": ", rel($e->getMessage()), "\n"; }';
    $p->setStub('<?php __HALT_COMPILER();');
}
function unlinkit($f) {
    try {
        var_dump(Phar::unlinkArchive($f));
    } catch (Throwable $e) {
        echo get_class($e), ': ', rel($e->getMessage()), "\n";
    }
}

echo "-- object\n";
make('a.phar');
$p = new Phar("$d/a.phar");
unlinkit("$d/a.phar");
var_dump(file_exists("$d/a.phar"));
unset($p);
unlinkit("$d/a.phar");
var_dump(file_exists("$d/a.phar"));
unlinkit("$d/a.phar");

echo "-- clone\n";
make('b.phar');
$p = new Phar("$d/b.phar");
$q = clone $p;
unset($p);
unlinkit("$d/b.phar");
unset($q);
unlinkit("$d/b.phar");

echo "-- PharFileInfo\n";
make('c.phar');
$p = new Phar("$d/c.phar");
$i = $p['x.txt'];
unset($p);
unlinkit("$d/c.phar");
unset($i);
unlinkit("$d/c.phar");

echo "-- entry stream\n";
make('e.phar');
$h = fopen("phar://$d/e.phar/x.txt", 'r');
unlinkit("$d/e.phar");
fclose($h);
unlinkit("$d/e.phar");

echo "-- directory handle\n";
make('g.phar');
$dh = opendir("phar://$d/g.phar/sub");
unlinkit("$d/g.phar");
closedir($dh);

echo "-- directories\n";
make('n.phar');
$p = new Phar("$d/n.phar");
$i = $p['sub'];
$j = new PharFileInfo("phar://$d/n.phar/sub");
unset($p);
unlinkit("$d/n.phar");
unset($i, $j);
make('o.phar');
$p = new Phar("$d/o.phar");
$p->addEmptyDir('empty');
$i = $p['empty'];
unset($p);
unlinkit("$d/o.phar");
unset($i);
unlinkit("$d/o.phar");

echo "-- PharData\n";
$t = new PharData("$d/t.tar");
$t['a'] = 'b';
unlinkit("$d/t.tar");
unset($t);
unlinkit("$d/t.tar");

echo "-- empty name\n";
unlinkit('');

echo "-- from within itself\n";
make('h.phar');
include "phar://$d/h.phar/in.php";
var_dump(file_exists("$d/h.phar"));
$cwd = getcwd();
chdir($d);
$target = 'h.phar';
include "phar://$d/h.phar/in.php";
var_dump(file_exists("$d/h.phar"));
unset($target);
chdir($cwd);

echo "-- forgotten\n";
make('k.phar', 'kept');
unlinkit("$d/k.phar");
$p = new Phar("$d/k.phar");
var_dump(count($p));
unset($p);
make('m.phar', 'kept');
$p = new Phar("$d/m.phar");
var_dump($p->getAlias(), file_get_contents('phar://kept/x.txt'));
unset($p);

foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
-- object
PharException: phar archive "D/a.phar" has open file handles or objects.  fclose() all file handles, and unset() all objects prior to calling unlinkArchive()
bool(true)
bool(true)
bool(false)
PharException: Unknown phar archive "D/a.phar": unable to open phar for reading "D/a.phar"
-- clone
PharException: phar archive "D/b.phar" has open file handles or objects.  fclose() all file handles, and unset() all objects prior to calling unlinkArchive()
bool(true)
-- PharFileInfo
PharException: phar archive "D/c.phar" has open file handles or objects.  fclose() all file handles, and unset() all objects prior to calling unlinkArchive()
bool(true)
-- entry stream
PharException: phar archive "D/e.phar" has open file handles or objects.  fclose() all file handles, and unset() all objects prior to calling unlinkArchive()
bool(true)
-- directory handle
bool(true)
-- directories
bool(true)
PharException: phar archive "D/o.phar" has open file handles or objects.  fclose() all file handles, and unset() all objects prior to calling unlinkArchive()
bool(true)
-- PharData
PharException: phar archive "D/t.tar" has open file handles or objects.  fclose() all file handles, and unset() all objects prior to calling unlinkArchive()
bool(true)
-- empty name
PharException: Unknown phar archive ""
-- from within itself
PharException: phar archive "D/h.phar" cannot be unlinked from within itself
bool(true)
bool(true)
bool(false)
-- forgotten
bool(true)
int(0)
string(4) "kept"
string(1) "x"
