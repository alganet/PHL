--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: converting an empty archive to the name of one already open
--DESCRIPTION--
A conversion with no entries to copy, whose new name is an archive already
open, takes that archive over instead of refusing the name: the open archive
gets the format asked for and is returned, entries and all (listed by name:
php reads their bytes back through the conversion's file). The rest of the
way runs on the SOURCE's name, so a source already on disk is refused by its
own path and a source name the result's kind would not take is refused as an
invalid extension. An archive in php's own format cannot be taken over: its
stub would come from the conversion's empty file. A source with entries is
still refused for the name.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharreuse-' . getmypid();
@mkdir($d);
function m($s) {
    global $d;
    return strtr(str_replace([$d, strtr($d, '\\', '/')], 'D', $s), '\\', '/');
}
function show($o) {
    $f = $o->isFileFormat(Phar::PHAR) ? 'phar' : ($o->isFileFormat(Phar::TAR) ? 'tar' : 'zip');
    $e = [];
    foreach (new RecursiveIteratorIterator($o) as $k => $v) {
        $e[] = substr(strtr($k, '\\', '/'), strlen(strtr('phar://' . $o->getPath(), '\\', '/')) + 1);
    }
    sort($e);
    return get_class($o) . ' ' . m($o->getPath()) . " $f [" . implode(',', $e) . ']';
}
function t($label, $open, $src, $conv, $srcOnDisk = false, $srcEntry = false) {
    global $d;
    $w = "$d/" . count(glob("$d/*"));
    mkdir($w);
    try {
        $o = $open === null ? null : (str_contains($open, 'phar') ? new Phar("$w/$open") : new PharData("$w/$open"));
        if ($o) $o['a'] = 'A';
        $s = str_contains($src, 'phar') ? new Phar("$w/$src") : new PharData("$w/$src");
        if ($srcOnDisk) { $s['z'] = 'Z'; unset($s['z']); }
        if ($srcEntry) $s['b'] = 'B';
        $r = show($conv($s));
        echo "$label: $r\n";
    } catch (Throwable $e) {
        echo "$label: ", get_class($e), ': ', m($e->getMessage()), "\n";
    }
    $f = array_map('basename', glob("$w/*"));
    sort($f);
    echo '  on disk: ', implode(' ', $f), "\n";
}
t('tar to zip', 'g.zip', 'g.tar', fn($s) => $s->convertToData(Phar::ZIP));
t('zip to tar', 'g.tar', 'g.zip', fn($s) => $s->convertToData(Phar::TAR));
t('executable to zip', 'h.phar.zip', 'h.phar', fn($s) => $s->convertToExecutable(Phar::ZIP));
t('shorter name', 'k.tar', 'k.tar.gz', fn($s) => $s->convertToData(Phar::TAR, Phar::NONE, 'tar'));
t('source on disk', 'g.zip', 'g.tar', fn($s) => $s->convertToData(Phar::ZIP), true);
t('source with an entry', 'g.zip', 'g.tar', fn($s) => $s->convertToData(Phar::ZIP), false, true);
t('executable source as data', 'm.tar', 'm.phar', fn($s) => $s->convertToData(Phar::TAR));
t('data source as executable', 'e.phar', 'e.tar', fn($s) => $s->convertToExecutable(Phar::PHAR, Phar::NONE, '.phar'));
t('phar format', 'f.phar', 'f.phar.tar', fn($s) => $s->convertToExecutable(Phar::PHAR));
foreach (glob("$d/*/*") as $f) unlink($f);
foreach (glob("$d/*") as $f) rmdir($f);
rmdir($d);
?>
--EXPECT--
tar to zip: PharData D/0/g.zip zip [a]
  on disk: g.zip
zip to tar: PharData D/1/g.tar tar [a]
  on disk: g.tar
executable to zip: Phar D/2/h.phar.zip zip [a]
  on disk: h.phar.zip
shorter name: PharData D/3/k.tar tar [a]
  on disk: k.tar
source on disk: BadMethodCallException: phar "D/4/g.tar" exists and must be unlinked prior to conversion
  on disk: g.tar g.zip
source with an entry: BadMethodCallException: Unable to add newly converted phar "D/5/g.zip" to the list of phars, a phar with that name already exists
  on disk: g.tar g.zip
executable source as data: BadMethodCallException: data phar "D/6/m.tar" has invalid extension tar
  on disk: m.tar
data source as executable: BadMethodCallException: phar "D/7/e.phar" has invalid extension phar
  on disk: e.phar
phar format: BadMethodCallException: unable to copy stub of old phar to new phar "D/8/f.phar"
  on disk: f.phar
