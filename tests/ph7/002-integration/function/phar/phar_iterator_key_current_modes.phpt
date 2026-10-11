--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: an archive's walk honours the directory iterator's key and current modes
--DESCRIPTION--
Phar and PharData take RecursiveDirectoryIterator's flags, and key() and
current() answer by them: KEY_AS_FILENAME keys by the entry's own name,
CURRENT_AS_PATHNAME yields the entry's url, and any other current mode
(CURRENT_AS_SELF, or one with no name) yields the iterator itself. Each mode
is the flag word under its mask, so a stray bit in another field changes
nothing. Past the end the filename key is empty, the pathname is the
directory's url, and a file info cannot be opened. setFlags() changes the
walk, and getChildren() carries the flags down.
--INI--
phar.readonly=0
--FILE--
<?php
$dir = sys_get_temp_dir();
$t = $dir . '/phlt-pharmodes-' . getmypid() . '.tar';
@unlink($t);
$p = new PharData($t);
$p->addFromString('a.txt', 'A');
$p->addFromString('sub/b.txt', 'B');
$p->addFromString('sub/deep/c.txt', 'C');
unset($p);
function strip($s) {
    global $dir;
    $real = realpath($dir) ?: $dir;
    $s = str_replace([strtr($real, '\\', '/'), $real, strtr($dir, '\\', '/'), $dir], 'T', $s);
    return str_replace('-' . getmypid() . '.', '.', $s);
}
function show($v, $self) {
    if (is_object($v)) {
        return ($v === $self ? 'SELF ' : '') . get_class($v) . '(' . strip($v->getPathname()) . ')';
    }
    return var_export(strip($v), true);
}
foreach ([0, 0x10, 0x20, 0x30, 0x40, 0x100, 0x110, 0x120, 0x300, 0x3120] as $fl) {
    echo "== ", dechex($fl), "\n";
    $q = new PharData($t, $fl);
    foreach ($q as $k => $v) {
        echo show($k, $q), " => ", show($v, $q), "\n";
    }
    echo "end key ", show($q->key(), $q), "\n";
    try {
        echo "end current ", show($q->current(), $q), "\n";
    } catch (Throwable $e) {
        echo "end current ", get_class($e), ": ", $e->getMessage(), "\n";
    }
    $it = new RecursiveIteratorIterator(new PharData($t, $fl), RecursiveIteratorIterator::SELF_FIRST);
    foreach ($it as $k => $v) {
        echo "  ", show($k, null), " => ", is_object($v) ? get_class($v) : show($v, null), "\n";
    }
}
echo "== setFlags\n";
$q = new PharData($t);
$q->setFlags(FilesystemIterator::KEY_AS_FILENAME | FilesystemIterator::CURRENT_AS_PATHNAME);
foreach ($q as $k => $v) {
    echo show($k, $q), " => ", show($v, $q), "\n";
}
$q->rewind();
$q->next();
$c = $q->getChildren();
printf("child flags %x\n", $c->getFlags());
foreach ($c as $k => $v) {
    echo show($k, $c), " => ", show($v, $c), "\n";
}
unset($q, $c, $it, $v);
Phar::unlinkArchive($t);

echo "== Phar\n";
$f = $dir . '/phlt-pharmodes-' . getmypid() . '.phar';
@unlink($f);
$ph = new Phar($f);
$ph->addFromString('d/y.php', '<?php');
unset($ph);
$ph = new Phar($f, FilesystemIterator::KEY_AS_FILENAME | FilesystemIterator::CURRENT_AS_SELF);
foreach ($ph as $k => $v) {
    echo show($k, $ph), " => ", show($v, $ph), "\n";
}
unset($ph, $v);
Phar::unlinkArchive($f);
?>
--EXPECT--
== 0
'phar://T/phlt-pharmodes.tar/a.txt' => PharFileInfo(phar://T/phlt-pharmodes.tar/a.txt)
'phar://T/phlt-pharmodes.tar/sub' => PharFileInfo(phar://T/phlt-pharmodes.tar/sub)
end key 'phar://T/phlt-pharmodes.tar/'
end current end current RuntimeException: Could not open file
  'phar://T/phlt-pharmodes.tar/a.txt' => PharFileInfo
  'phar://T/phlt-pharmodes.tar/sub' => PharFileInfo
  'phar://T/phlt-pharmodes.tar/sub/b.txt' => PharFileInfo
  'phar://T/phlt-pharmodes.tar/sub/deep' => PharFileInfo
  'phar://T/phlt-pharmodes.tar/sub/deep/c.txt' => PharFileInfo
== 10
'phar://T/phlt-pharmodes.tar/a.txt' => SELF PharData(phar://T/phlt-pharmodes.tar/a.txt)
'phar://T/phlt-pharmodes.tar/sub' => SELF PharData(phar://T/phlt-pharmodes.tar/sub)
end key 'phar://T/phlt-pharmodes.tar/'
end current SELF PharData()
  'phar://T/phlt-pharmodes.tar/a.txt' => PharData
  'phar://T/phlt-pharmodes.tar/sub' => PharData
  'phar://T/phlt-pharmodes.tar/sub/b.txt' => PharData
  'phar://T/phlt-pharmodes.tar/sub/deep' => PharData
  'phar://T/phlt-pharmodes.tar/sub/deep/c.txt' => PharData
== 20
'phar://T/phlt-pharmodes.tar/a.txt' => 'phar://T/phlt-pharmodes.tar/a.txt'
'phar://T/phlt-pharmodes.tar/sub' => 'phar://T/phlt-pharmodes.tar/sub'
end key 'phar://T/phlt-pharmodes.tar/'
end current 'phar://T/phlt-pharmodes.tar/'
  'phar://T/phlt-pharmodes.tar/a.txt' => 'phar://T/phlt-pharmodes.tar/a.txt'
  'phar://T/phlt-pharmodes.tar/sub' => 'phar://T/phlt-pharmodes.tar/sub'
  'phar://T/phlt-pharmodes.tar/sub/b.txt' => 'phar://T/phlt-pharmodes.tar/sub/b.txt'
  'phar://T/phlt-pharmodes.tar/sub/deep' => 'phar://T/phlt-pharmodes.tar/sub/deep'
  'phar://T/phlt-pharmodes.tar/sub/deep/c.txt' => 'phar://T/phlt-pharmodes.tar/sub/deep/c.txt'
== 30
'phar://T/phlt-pharmodes.tar/a.txt' => SELF PharData(phar://T/phlt-pharmodes.tar/a.txt)
'phar://T/phlt-pharmodes.tar/sub' => SELF PharData(phar://T/phlt-pharmodes.tar/sub)
end key 'phar://T/phlt-pharmodes.tar/'
end current SELF PharData()
  'phar://T/phlt-pharmodes.tar/a.txt' => PharData
  'phar://T/phlt-pharmodes.tar/sub' => PharData
  'phar://T/phlt-pharmodes.tar/sub/b.txt' => PharData
  'phar://T/phlt-pharmodes.tar/sub/deep' => PharData
  'phar://T/phlt-pharmodes.tar/sub/deep/c.txt' => PharData
== 40
'phar://T/phlt-pharmodes.tar/a.txt' => SELF PharData(phar://T/phlt-pharmodes.tar/a.txt)
'phar://T/phlt-pharmodes.tar/sub' => SELF PharData(phar://T/phlt-pharmodes.tar/sub)
end key 'phar://T/phlt-pharmodes.tar/'
end current SELF PharData()
  'phar://T/phlt-pharmodes.tar/a.txt' => PharData
  'phar://T/phlt-pharmodes.tar/sub' => PharData
  'phar://T/phlt-pharmodes.tar/sub/b.txt' => PharData
  'phar://T/phlt-pharmodes.tar/sub/deep' => PharData
  'phar://T/phlt-pharmodes.tar/sub/deep/c.txt' => PharData
== 100
'a.txt' => PharFileInfo(phar://T/phlt-pharmodes.tar/a.txt)
'sub' => PharFileInfo(phar://T/phlt-pharmodes.tar/sub)
end key ''
end current end current RuntimeException: Could not open file
  'a.txt' => PharFileInfo
  'sub' => PharFileInfo
  'b.txt' => PharFileInfo
  'deep' => PharFileInfo
  'c.txt' => PharFileInfo
== 110
'a.txt' => SELF PharData(phar://T/phlt-pharmodes.tar/a.txt)
'sub' => SELF PharData(phar://T/phlt-pharmodes.tar/sub)
end key ''
end current SELF PharData()
  'a.txt' => PharData
  'sub' => PharData
  'b.txt' => PharData
  'deep' => PharData
  'c.txt' => PharData
== 120
'a.txt' => 'phar://T/phlt-pharmodes.tar/a.txt'
'sub' => 'phar://T/phlt-pharmodes.tar/sub'
end key ''
end current 'phar://T/phlt-pharmodes.tar/'
  'a.txt' => 'phar://T/phlt-pharmodes.tar/a.txt'
  'sub' => 'phar://T/phlt-pharmodes.tar/sub'
  'b.txt' => 'phar://T/phlt-pharmodes.tar/sub/b.txt'
  'deep' => 'phar://T/phlt-pharmodes.tar/sub/deep'
  'c.txt' => 'phar://T/phlt-pharmodes.tar/sub/deep/c.txt'
== 300
'phar://T/phlt-pharmodes.tar/a.txt' => PharFileInfo(phar://T/phlt-pharmodes.tar/a.txt)
'phar://T/phlt-pharmodes.tar/sub' => PharFileInfo(phar://T/phlt-pharmodes.tar/sub)
end key 'phar://T/phlt-pharmodes.tar/'
end current end current RuntimeException: Could not open file
  'phar://T/phlt-pharmodes.tar/a.txt' => PharFileInfo
  'phar://T/phlt-pharmodes.tar/sub' => PharFileInfo
  'phar://T/phlt-pharmodes.tar/sub/b.txt' => PharFileInfo
  'phar://T/phlt-pharmodes.tar/sub/deep' => PharFileInfo
  'phar://T/phlt-pharmodes.tar/sub/deep/c.txt' => PharFileInfo
== 3120
'a.txt' => 'phar://T/phlt-pharmodes.tar/a.txt'
'sub' => 'phar://T/phlt-pharmodes.tar/sub'
end key ''
end current 'phar://T/phlt-pharmodes.tar/'
  'a.txt' => 'phar://T/phlt-pharmodes.tar/a.txt'
  'sub' => 'phar://T/phlt-pharmodes.tar/sub'
  'b.txt' => 'phar://T/phlt-pharmodes.tar/sub/b.txt'
  'deep' => 'phar://T/phlt-pharmodes.tar/sub/deep'
  'c.txt' => 'phar://T/phlt-pharmodes.tar/sub/deep/c.txt'
== setFlags
'a.txt' => 'phar://T/phlt-pharmodes.tar/a.txt'
'sub' => 'phar://T/phlt-pharmodes.tar/sub'
child flags 120
'b.txt' => 'phar://T/phlt-pharmodes.tar/sub/b.txt'
'deep' => 'phar://T/phlt-pharmodes.tar/sub/deep'
== Phar
'd' => SELF Phar(phar://T/phlt-pharmodes.phar/d)
