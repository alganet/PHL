--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a zip-based phar keeps its stub and alias as members, its metadata in comments
--DESCRIPTION--
A Phar named `.phar.zip` is a zip. Its magic `.phar` directory carries the
stub and the alias as members, and last `signature.bin`: two words (kind,
length) and the digest of the local records before it, the central directory
before its record, and the zip comment. Metadata is not a member here: the
archive's is the zip comment and each entry's its central record's comment.
Every record is php's: version fields zero, the UTF-8 name flag, and the mode
in an Info-ZIP `nu` extra field. A changed byte fails the signature, through
the constructor and the stream wrapper alike. A PharData zip has no stub and
no signature unless one is asked for.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharzip-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
function members($f) {
    $z = file_get_contents($f);
    $e = strrpos($z, "PK\x05\x06");
    $eocd = unpack('vdisk/vcdisk/vhere/vcount/Vsize/Voff/vclen', substr($z, $e + 4));
    for ($o = $eocd['off'], $i = 0; $i < $eocd['count']; $i++) {
        $c = unpack('vmade/vneed/vflag/vmeth/vtime/vdate/Vcrc/Vcsz/Vusz/vnl/vel/vcl/vdisk/vint/Vext/Vlocal',
            substr($z, $o + 4));
        $name = substr($z, $o + 46, $c['nl']);
        $extra = substr($z, $o + 46 + $c['nl'], $c['el']);
        $comment = substr($z, $o + 46 + $c['nl'] + $c['el'], $c['cl']);
        $l = unpack('vver/vflag/vmeth/vtime/vdate/Vcrc/Vcsz/Vusz/vnl/vel', substr($z, $c['local'] + 4));
        $body = substr($z, $c['local'] + 30 + $l['nl'] + $l['el'], $c['csz']);
        printf("  %s meth=%d size=%d versions=%d/%d/%d flags=%d/%d attrs=%d/%d extra=%s/%d",
            $name, $c['meth'], $c['usz'], $c['made'], $c['need'], $l['ver'], $c['flag'], $l['flag'],
            $c['int'], $c['ext'], substr($extra, 0, 2), strlen($extra));
        if ($extra === substr($z, $c['local'] + 30 + $l['nl'], $l['el'])) {
            echo " (same)";
        }
        if (str_starts_with($name, '.phar/')) {
            printf(" mode=%o", unpack('v', substr($extra, 8, 2))[1]);
        }
        if ($comment !== '') {
            echo " comment=", $comment;
        }
        if ($name === '.phar/signature.bin') {
            $w = unpack('Vkind/Vlen', $body);
            echo " kind=$w[kind] len=$w[len]";
        } elseif (str_starts_with($name, '.phar/')) {
            echo " ", json_encode($body);
        }
        echo "\n";
        $o += 46 + $c['nl'] + $c['el'] + $c['cl'];
    }
    echo "  end: entries=$eocd[here]/$eocd[count] comment=", json_encode(substr($z, $e + 22)), "\n";
}
function show($label, $fn) {
    try {
        $r = $fn();
        echo $label, ": ", rel(var_export($r, true)), "\n";
    } catch (Throwable $e) {
        echo $label, ": ", get_class($e), ": ", rel($e->getMessage()), "\n";
    }
}

echo "-- new executable zip\n";
$f = "$d/x.phar.zip";
$p = new Phar($f, 0, 'zipalias');
$p['a.txt'] = 'hello';
$p->addEmptyDir('empty');
$p['sub/b.txt'] = str_repeat('B', 300);
$p['sub/b.txt']->compress(Phar::GZ);
$p['a.txt']->setMetadata(['m' => 1]);
$p->setMetadata('top');
var_dump($p->isFileFormat(Phar::ZIP), $p->isFileFormat(Phar::PHAR), count($p));
var_dump($p->getSignature()['hash_type']);
unset($p);
members($f);

echo "-- reopened\n";
$p = new Phar($f);
var_dump(count($p), $p->getAlias(), $p->getMetadata(), $p['a.txt']->getMetadata(),
    $p->getStub(), $p->getSignature()['hash_type']);
foreach (new RecursiveIteratorIterator($p, RecursiveIteratorIterator::SELF_FIRST) as $k => $v) {
    echo "  ", rel($k), $v->isDir() ? "/" : " " . strlen($v->getContent()), $v->isCompressed() ? " gz" : "", "\n";
}
var_dump(file_get_contents("phar://$f/a.txt"), is_dir("phar://$f/empty"));

echo "-- setStub\n";
show('no halt token', fn() => $p->setStub('<?php echo 1;'));
var_dump($p->setStub("<?php echo 'hi'; __halt_compiler(); junk"));
unset($p);
$p = new Phar($f);
var_dump($p->getStub());
unset($p);

echo "-- a changed byte\n";
$t = "$d/t.phar.zip";
file_put_contents($t, str_replace('hello', 'jello', file_get_contents($f)));
show('new Phar', fn() => new Phar($t));
var_dump(@file_get_contents("phar://$t/a.txt"));
echo rel(error_get_last()['message']), "\n";

echo "-- data zip\n";
$g = "$d/y.zip";
$q = new PharData($g);
$q['one.txt'] = 'ONE';
$q->setMetadata('dm');
$q['one.txt']->setMetadata('em');
unset($q);
members($g);
$q = new PharData($g);
var_dump(count($q), $q->getMetadata(), $q['one.txt']->getMetadata(), $q->getStub(), $q->getSignature());
unset($q);

echo "-- data zip with a signature asked for\n";
$h = "$d/s.zip";
$r = new PharData($h);
$r['one.txt'] = 'ONE';
$r->setSignatureAlgorithm(Phar::SHA1);
unset($r);
members($h);
$r = new PharData($h);
var_dump($r->getSignature()['hash_type']);
unset($r);

foreach ([$f, $t, $g, $h] as $x) {
    @unlink($x);
}
@rmdir($d);
?>
--EXPECT--
-- new executable zip
bool(true)
bool(false)
int(5)
string(7) "SHA-256"
  a.txt meth=0 size=5 versions=0/0/0 flags=2048/2048 attrs=0/0 extra=nu/18 (same) comment=a:1:{s:1:"m";i:1;}
  .phar/alias.txt meth=0 size=8 versions=0/0/0 flags=2048/2048 attrs=0/0 extra=nu/18 (same) mode=666 "zipalias"
  .phar/stub.php meth=0 size=60 versions=0/0/0 flags=2048/2048 attrs=0/0 extra=nu/18 (same) mode=666 "<?php \/\/ zip-based phar archive stub file\n__HALT_COMPILER();"
  empty/ meth=0 size=0 versions=0/0/0 flags=2048/2048 attrs=0/0 extra=nu/18 (same)
  sub/b.txt meth=8 size=300 versions=0/0/0 flags=2048/2048 attrs=0/0 extra=nu/18 (same)
  .phar/signature.bin meth=0 size=40 versions=0/0/0 flags=2048/2048 attrs=0/0 extra=nu/18 (same) mode=0 kind=3 len=32
  end: entries=6/6 comment="s:3:\"top\";"
-- reopened
int(5)
string(8) "zipalias"
string(3) "top"
array(1) {
  ["m"]=>
  int(1)
}
string(60) "<?php // zip-based phar archive stub file
__HALT_COMPILER();"
string(7) "SHA-256"
  phar://D/x.phar.zip/a.txt 5
  phar://D/x.phar.zip/empty/
  phar://D/x.phar.zip/sub/
  phar://D/x.phar.zip/sub/b.txt 300 gz
string(5) "hello"
bool(true)
-- setStub
no halt token: PharException: illegal stub for zip-based phar "D/x.phar.zip"
bool(true)
string(40) "<?php echo 'hi'; __halt_compiler(); ?>
"
-- a changed byte
new Phar: UnexpectedValueException: phar error: signature cannot be verified: broken signature in zip-based phar "D/t.phar.zip"
bool(false)
file_get_contents(phar://D/t.phar.zip/a.txt): Failed to open stream: phar error: signature cannot be verified: broken signature in zip-based phar "D/t.phar.zip"
-- data zip
  one.txt meth=0 size=3 versions=0/0/0 flags=2048/2048 attrs=0/0 extra=nu/18 (same) comment=s:2:"em";
  end: entries=1/1 comment="s:2:\"dm\";"
int(1)
string(2) "dm"
string(2) "em"
string(0) ""
bool(false)
-- data zip with a signature asked for
  one.txt meth=0 size=3 versions=0/0/0 flags=2048/2048 attrs=0/0 extra=nu/18 (same)
  .phar/signature.bin meth=0 size=28 versions=0/0/0 flags=2048/2048 attrs=0/0 extra=nu/18 (same) mode=0 kind=2 len=20
  end: entries=2/2 comment=""
string(5) "SHA-1"
