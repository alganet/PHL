--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Reading a tar phar's hard or symbolic link reads the entry it resolves to; a dangling, circular or (from php's third asking) subdirectory-relative one is refused
--EXTENSIONS--
phar
--INI--
phar.readonly=0
--FILE--
<?php
$d = __DIR__ . '/phar_tar_links.d';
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
$tar = file_('a.txt', 'AAA') . file_('dir/b.txt', 'BBB')
     . hdr('sym', 0, '2', 'a.txt')
     . hdr('hard', 0, '1', 'a.txt')
     . hdr('dir/rel', 0, '2', 'b.txt')
     . hdr('dir/abs', 0, '2', '/a.txt')
     . hdr('dir/chain', 0, '2', 'rel')
     . hdr('dangling', 0, '2', 'nowhere')
     . hdr('loop1', 0, '2', 'loop2') . hdr('loop2', 0, '2', 'loop1')
     . str_repeat("\0", 1024);
file_put_contents("$d/l.tar", $tar);
$p = new PharData("$d/l.tar");
foreach (['sym', 'hard', 'dir/rel', 'dir/abs', 'dir/chain', 'dangling', 'loop1'] as $n) {
    $r = @file_get_contents("phar://$d/l.tar/$n");
    echo str_pad($n, 10), ' read: ', var_export($r, true),
        $r === false ? ' (' . str_replace([$d, strtr($d, '/', '\\'), strtr($d, '\\', '/')], 'D', error_get_last()['message']) . ')' : '',
        ', getContent: ', var_export($p[$n]->getContent(), true), "\n";
}
$p['sym'] = 'own';
echo 'after write: ', file_get_contents("phar://$d/l.tar/sym"), ' / ', file_get_contents("phar://$d/l.tar/a.txt"), "\n";
unset($p);
foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
sym        read: 'AAA', getContent: 'AAA'
hard       read: 'AAA', getContent: 'AAA'
dir/rel    read: false (file_get_contents(phar://D/l.tar/dir/rel): Failed to open stream: phar error: "dir/rel" is not a file in phar "D/l.tar"), getContent: ''
dir/abs    read: 'AAA', getContent: 'AAA'
dir/chain  read: false (file_get_contents(phar://D/l.tar/dir/chain): Failed to open stream: phar error: "dir/chain" is not a file in phar "D/l.tar"), getContent: ''
dangling   read: false (file_get_contents(phar://D/l.tar/dangling): Failed to open stream: phar error: "dangling" is not a file in phar "D/l.tar"), getContent: ''
loop1      read: false (file_get_contents(phar://D/l.tar/loop1): Failed to open stream: phar error: "loop1" is not a file in phar "D/l.tar"), getContent: ''
after write: own / AAA
