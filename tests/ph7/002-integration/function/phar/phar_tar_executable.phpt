--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a tar-based phar keeps its stub, alias, metadata and signature as members
--DESCRIPTION--
A Phar named `.phar.tar` is a tar whose magic `.phar` directory carries what
php's own format puts in its manifest: `stub.php`, `alias.txt`, `.metadata.bin`
and one `.metadata/<entry>/.metadata.bin` per entry, then `signature.bin`, the
digest of every byte before its own header. The members are entries (count()
has them) that the walk, the directory stream and extractTo() never show.
A file of that shape is read as a tar even though its stub holds the halt
token, and a changed byte fails its signature. A PharData tar has no stub and
no signature, but its metadata is a member all the same.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-phartar-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
function members($f) {
    $b = file_get_contents($f);
    for ($o = 0; $o + 512 <= strlen($b); $o += 512) {
        $n = rtrim(substr($b, $o, 100), "\0");
        if ($n === '') {
            echo "  end: ", strlen($b) - $o, " zero bytes\n";
            break;
        }
        $sz = octdec(trim(substr($b, $o + 124, 12)));
        $body = substr($b, $o + 512, $sz);
        echo "  $n $sz";
        if (str_starts_with($n, '.phar/')) {
            echo " mode=", trim(substr($b, $o + 100, 8), "\0 ");
        }
        if ($n === '.phar/signature.bin') {
            $w = unpack('Vkind/Vlen', $body);
            echo " kind=", $w['kind'], " len=", $w['len'];
        } elseif ($n !== 'a.txt' && $n !== 'b.txt') {
            echo " ", json_encode($body);
        }
        echo "\n";
        $o += (int)ceil($sz / 512) * 512;
    }
}

echo "-- new executable tar\n";
$f = "$d/x.phar.tar";
$p = new Phar($f, 0, 'tal');
var_dump(count($p), $p->getStub());
$p['a.txt'] = 'hello';
$p['s/one.php'] = '<?php return 1;';
$p->setMetadata(['k' => 1]);
$p['a.txt']->setMetadata('m');
var_dump($p->isFileFormat(Phar::TAR), count($p), $p->getSignature()['hash_type']);
unset($p);
members($f);

echo "-- reopened\n";
$p = new Phar($f);
var_dump(count($p), $p->getAlias(), $p->getMetadata(), $p['a.txt']->getMetadata(), $p->getStub());
foreach (new RecursiveIteratorIterator($p) as $k => $v) echo rel($k), "\n";
var_dump(scandir("phar://$f/"), scandir("phar://$f/.phar"), isset($p['.phar/stub.php']));
var_dump(include 'phar://tal/s/one.php');
$p->extractTo("$d/out");
var_dump(scandir("$d/out"));
foreach (['.phar/stub.php', '.phar/alias.txt', '.phar/x'] as $n) {
    try { $p[$n] = 'no'; } catch (Throwable $e) { echo get_class($e), ': ', rel($e->getMessage()), "\n"; }
}

echo "-- setStub\n";
foreach (["<?php echo 1; __halt_compiler(); trailing", "no halt here"] as $s) {
    try { var_dump($p->setStub($s)); } catch (Throwable $e) { echo get_class($e), ': ', rel($e->getMessage()), "\n"; }
    echo json_encode($p->getStub()), "\n";
}
unset($p);

echo "-- a changed byte\n";
$b = file_get_contents($f);
$b[512] = $b[512] === 'x' ? 'y' : 'x';
file_put_contents("$d/z.phar.tar", $b);
try { new Phar("$d/z.phar.tar"); echo "opened\n"; } catch (Throwable $e) { echo get_class($e), ': ', rel($e->getMessage()), "\n"; }

echo "-- data tar\n";
$t = new PharData("$d/y.tar");
$t['a.txt'] = 'A';
$t->setMetadata(['m' => 1]);
$t['b.txt'] = 'B';
unset($t);
members("$d/y.tar");
$t = new PharData("$d/y.tar");
var_dump(count($t), $t->getMetadata(), $t->getSignature(), $t->getStub());
unset($t);

$it = new RecursiveIteratorIterator(new RecursiveDirectoryIterator($d, FilesystemIterator::SKIP_DOTS), RecursiveIteratorIterator::CHILD_FIRST);
foreach ($it as $e) { $e->isDir() ? rmdir($e->getPathname()) : unlink($e->getPathname()); }
rmdir($d);
?>
--EXPECT--
-- new executable tar
int(0)
string(0) ""
bool(true)
int(6)
string(7) "SHA-256"
  a.txt 5
  .phar/alias.txt 3 mode=0000666 "tal"
  .phar/stub.php 60 mode=0000666 "<?php \/\/ tar-based phar archive stub file\n__HALT_COMPILER();"
  s/one.php 15 "<?php return 1;"
  .phar/.metadata.bin 18 mode=0000000 "a:1:{s:1:\"k\";i:1;}"
  .phar/.metadata/a.txt/.metadata.bin 8 mode=0000000 "s:1:\"m\";"
  .phar/signature.bin 40 mode=0000666 kind=3 len=32
  end: 1024 zero bytes
-- reopened
int(6)
string(3) "tal"
array(1) {
  ["k"]=>
  int(1)
}
string(1) "m"
string(60) "<?php // tar-based phar archive stub file
__HALT_COMPILER();"
phar://D/x.phar.tar/a.txt
phar://D/x.phar.tar/s/one.php
array(2) {
  [0]=>
  string(5) "a.txt"
  [1]=>
  string(1) "s"
}
array(0) {
}
bool(false)
int(1)
array(4) {
  [0]=>
  string(1) "."
  [1]=>
  string(2) ".."
  [2]=>
  string(5) "a.txt"
  [3]=>
  string(1) "s"
}
BadMethodCallException: Cannot set stub ".phar/stub.php" directly in phar "D/x.phar.tar", use setStub
BadMethodCallException: Cannot set alias ".phar/alias.txt" directly in phar "D/x.phar.tar", use setAlias
BadMethodCallException: Cannot set any files or directories in magic ".phar" directory
-- setStub
bool(true)
"<?php echo 1; __halt_compiler(); ?>\r\n"
PharException: illegal stub for tar-based phar "D/x.phar.tar"
"<?php echo 1; __halt_compiler(); ?>\r\n"
-- a changed byte
UnexpectedValueException: phar error: tar-based phar "D/z.phar.tar" signature cannot be verified: broken signature
-- data tar
  a.txt 1
  .phar/.metadata.bin 18 mode=0000000 "a:1:{s:1:\"m\";i:1;}"
  b.txt 1
  end: 1024 zero bytes
int(3)
array(1) {
  ["m"]=>
  int(1)
}
bool(false)
string(0) ""
