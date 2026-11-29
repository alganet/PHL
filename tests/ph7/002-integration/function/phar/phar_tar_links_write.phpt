--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A rewritten tar phar keeps its link entries as links, a conversion keeps their targets on plain records, and a target of 100 bytes cannot be written
--EXTENSIONS--
phar
zlib
--INI--
phar.readonly=0
--FILE--
<?php
$d = __DIR__ . '/phar_tar_links_write.d';
@mkdir($d);
function hdr($name, $size, $type = '0', $link = '') {
    $h = str_pad($name, 100, "\0") . str_pad("0000644", 8, "\0") . str_pad("0000000", 8, "\0")
       . str_pad("0000000", 8, "\0") . str_pad(sprintf("%011o", $size), 12, "\0")
       . str_pad(sprintf("%011o", 1700000000), 12, "\0") . str_repeat(' ', 8) . $type
       . str_pad($link, 100, "\0") . "ustar\0" . "00";
    $h = str_pad($h, 512, "\0");
    $sum = 0;
    for ($i = 0; $i < 512; $i++) $sum += ord($h[$i]);
    return substr_replace($h, sprintf("%06o\0 ", $sum), 148, 8);
}
function file_($name, $body) {
    return hdr($name, strlen($body)) . str_pad($body, (int)ceil(strlen($body) / 512) * 512, "\0");
}
function members($bytes) {
    $out = [];
    for ($o = 0; $o + 512 <= strlen($bytes); ) {
        $h = substr($bytes, $o, 512);
        if (trim($h, "\0") === '') break;
        $name = rtrim(substr($h, 0, 100), "\0");
        $size = octdec(trim(substr($h, 124, 12), " \0"));
        $link = rtrim(substr($h, 157, 100), "\0");
        if (strncmp($name, '.phar/', 6) !== 0) {
            $out[] = $name . ':' . ($h[156] === "\0" ? 'NUL' : $h[156]) . ($link !== '' ? "->$link" : '');
        }
        $o += 512 + (int)ceil($size / 512) * 512;
    }
    return implode(' ', $out);
}
$tar = file_('a.txt', 'AAA') . file_('dir/b.txt', 'BBB')
     . hdr('sym', 0, '2', 'a.txt') . hdr('hard', 0, '1', 'a.txt')
     . hdr('dir/rel', 0, '2', 'b.txt') . hdr('gone', 0, '2', 'nowhere')
     . str_repeat("\0", 1024);
file_put_contents("$d/w.tar", $tar);
$p = new PharData("$d/w.tar");
var_dump(@file_get_contents("phar://$d/w.tar/dir/rel"));
$p['new.txt'] = 'N';
echo 'rewritten: ', members(file_get_contents("$d/w.tar")), "\n";
$p['sym'] = 'own';
echo 'sym written: ', members(file_get_contents("$d/w.tar")), "\n";
$z = $p->compress(Phar::GZ);
echo 'converted: ', members(gzdecode(file_get_contents("$d/w.tar.gz"))), "\n";
unset($p, $z);
file_put_contents("$d/long.tar", file_('a.txt', 'A') . hdr('l', 0, '2', str_repeat('x', 100)) . str_repeat("\0", 1024));
$p = new PharData("$d/long.tar");
try {
    $p->compress(Phar::GZ);
} catch (BadMethodCallException $e) {
    echo str_replace([$d, strtr($d, '/', '\\'), strtr($d, '\\', '/')], 'D', $e->getMessage()), "\n";
}
unset($p);
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
bool(false)
rewritten: a.txt:0 dir/b.txt:0 sym:2->a.txt hard:1->a.txt dir:2->b.txt gone:2->nowhere new.txt:0
sym written: a.txt:0 dir/b.txt:0 sym:0 hard:1->a.txt dir:2->b.txt gone:2->nowhere new.txt:0
converted: a.txt:0 dir/b.txt:0 sym:0 hard:0->a.txt dir:0->b.txt gone:0->nowhere new.txt:0
tar-based phar "D/long.tar.gz" cannot be created, link "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx" is too long for format
