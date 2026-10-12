--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: an entry open follows php's table of mode strings
--DESCRIPTION--
php's phar opener reads the mode STRING: `a` is refused before anything else
is asked, a write is `w...` or exactly `r+`, and every other mode -- `x`, `c`,
`rb+` -- is a read open whose writes fail with the archive file's own notice.
Only `w` may name an archive that is not there yet, and it is created when
the name is one an executable phar is made under. A write opens the archive
as an executable phar, so a plain `.tar` or `.zip` is `Cannot create phar`
whether or not it exists; `phar.readonly` refuses a write unless the archive
was already open as data. `r+` writes over the entry in place and never makes
one; no write may name the archive's root; and a seek past the entry's end
is refused.
--INI--
phar.readonly=0
--FILE--
<?php
$d = sys_get_temp_dir() . '/phlt-pharmode-' . getmypid();
@mkdir($d);
function rel($s) {
    global $d;
    $real = realpath($d);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($d, '\\', '/'), $d], 'D', $s);
}
set_error_handler(function ($no, $msg) { echo "  [$no] ", rel($msg), "\n"; return true; });
$p = new Phar("$d/e.phar"); $p['x.txt'] = 'hello'; unset($p);
$p = new PharData("$d/e.tar"); $p['x.txt'] = 'hello'; unset($p);

$n = 0;
function cell($ro, $arch, $ent, $m) {
    global $d, $n;
    $n++;
    $name = $arch;
    if ($arch === 'e.phar' || $arch === 'e.tar') {
        $name = "c$n" . substr($arch, 1);
        copy("$d/$arch", "$d/$name");
    } else {
        $name = "n$n" . $arch;
    }
    $url = "phar://$d/$name/$ent";
    echo "$arch/$ent [$m]\n";
    $h = fopen($url, $m);
    if ($h) {
        var_dump(fwrite($h, 'AB'));
        fclose($h);
        clearstatcache();
        echo "  now: ", var_export(@file_get_contents($url), true), "\n";
    }
    echo "  on disk: ", is_file("$d/$name") ? 'yes' : 'no', "\n";
}
foreach ([0, 1] as $ro) {
    echo "=== phar.readonly=$ro\n";
    ini_set('phar.readonly', (string)$ro);
    foreach ([['e.phar', 'x.txt'], ['e.phar', 'new.txt'], ['e.tar', 'x.txt'], ['.phar', 'x.txt'], ['.tar', 'x.txt'], ['', 'x.txt']] as [$a, $e]) {
        foreach (['r', 'r+', 'rb+', 'w', 'w+', 'a', 'x', 'c+'] as $m) {
            cell($ro, $a, $e, $m);
        }
    }
}
ini_set('phar.readonly', '0');

echo "=== positions\n";
foreach (['r+', 'w+'] as $m) {
    copy("$d/e.phar", "$d/pos.phar");
    $h = fopen("phar://$d/pos.phar/x.txt", $m);
    fwrite($h, 'AB');
    var_dump(fseek($h, 0), fread($h, 20), fseek($h, 40), ftell($h));
    fwrite($h, 'Z');
    fclose($h);
    var_dump(file_get_contents("phar://$d/pos.phar/x.txt"));
    Phar::unlinkArchive("$d/pos.phar");
}

echo "=== no entry\n";
var_dump(fopen("phar://$d/root.phar", 'w'), fopen("phar://$d/e.phar/", 'w'), is_file("$d/root.phar"));

echo "=== data archive already open\n";
ini_set('phar.readonly', '1');
$t = new PharData("$d/e.tar");
var_dump(fopen("phar://$d/e.tar/x.txt", 'w'));
var_dump(file_put_contents("phar://$d/e.tar/x.txt", 'z', FILE_APPEND));
unset($t);
ini_set('phar.readonly', '0');

foreach (glob("$d/*") as $f) unlink($f);
rmdir($d);
?>
--EXPECT--
=== phar.readonly=0
e.phar/x.txt [r]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
e.phar/x.txt [r+]
int(2)
  now: 'ABllo'
  on disk: yes
e.phar/x.txt [rb+]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
e.phar/x.txt [w]
int(2)
  now: 'AB'
  on disk: yes
e.phar/x.txt [w+]
int(2)
  now: 'AB'
  on disk: yes
e.phar/x.txt [a]
  [2] fopen(phar://D/c6.phar/x.txt): Failed to open stream: phar error: open mode append not supported
  on disk: yes
e.phar/x.txt [x]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
e.phar/x.txt [c+]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
e.phar/new.txt [r]
  [2] fopen(phar://D/c9.phar/new.txt): Failed to open stream: phar error: "new.txt" is not a file in phar "D/c9.phar"
  on disk: yes
e.phar/new.txt [r+]
  [2] fopen(phar://D/c10.phar/new.txt): Failed to open stream: phar error: file "new.txt" could not be created in phar "D/c10.phar"
  on disk: yes
e.phar/new.txt [rb+]
  [2] fopen(phar://D/c11.phar/new.txt): Failed to open stream: phar error: "new.txt" is not a file in phar "D/c11.phar"
  on disk: yes
e.phar/new.txt [w]
int(2)
  now: 'AB'
  on disk: yes
e.phar/new.txt [w+]
int(2)
  now: 'AB'
  on disk: yes
e.phar/new.txt [a]
  [2] fopen(phar://D/c14.phar/new.txt): Failed to open stream: phar error: open mode append not supported
  on disk: yes
e.phar/new.txt [x]
  [2] fopen(phar://D/c15.phar/new.txt): Failed to open stream: phar error: "new.txt" is not a file in phar "D/c15.phar"
  on disk: yes
e.phar/new.txt [c+]
  [2] fopen(phar://D/c16.phar/new.txt): Failed to open stream: phar error: "new.txt" is not a file in phar "D/c16.phar"
  on disk: yes
e.tar/x.txt [r]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
e.tar/x.txt [r+]
  [2] fopen(phar://D/c18.tar/x.txt): Failed to open stream: Cannot create phar 'D/c18.tar', file extension (or combination) not recognised or the directory does not exist
  on disk: yes
e.tar/x.txt [rb+]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
e.tar/x.txt [w]
  [2] fopen(phar://D/c20.tar/x.txt): Failed to open stream: Cannot create phar 'D/c20.tar', file extension (or combination) not recognised or the directory does not exist
  on disk: yes
e.tar/x.txt [w+]
  [2] fopen(phar://D/c21.tar/x.txt): Failed to open stream: Cannot create phar 'D/c21.tar', file extension (or combination) not recognised or the directory does not exist
  on disk: yes
e.tar/x.txt [a]
  [2] fopen(phar://D/c22.tar/x.txt): Failed to open stream: phar error: open mode append not supported
  on disk: yes
e.tar/x.txt [x]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
e.tar/x.txt [c+]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
.phar/x.txt [r]
  [2] fopen(phar://D/n25.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n25.phar/x.txt"
  on disk: no
.phar/x.txt [r+]
  [2] fopen(phar://D/n26.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n26.phar/x.txt"
  on disk: no
.phar/x.txt [rb+]
  [2] fopen(phar://D/n27.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n27.phar/x.txt"
  on disk: no
.phar/x.txt [w]
int(2)
  now: 'AB'
  on disk: yes
.phar/x.txt [w+]
int(2)
  now: 'AB'
  on disk: yes
.phar/x.txt [a]
  [2] fopen(phar://D/n30.phar/x.txt): Failed to open stream: phar error: open mode append not supported
  on disk: no
.phar/x.txt [x]
  [2] fopen(phar://D/n31.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n31.phar/x.txt"
  on disk: no
.phar/x.txt [c+]
  [2] fopen(phar://D/n32.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n32.phar/x.txt"
  on disk: no
.tar/x.txt [r]
  [2] fopen(phar://D/n33.tar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n33.tar/x.txt"
  on disk: no
.tar/x.txt [r+]
  [2] fopen(phar://D/n34.tar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n34.tar/x.txt"
  on disk: no
.tar/x.txt [rb+]
  [2] fopen(phar://D/n35.tar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n35.tar/x.txt"
  on disk: no
.tar/x.txt [w]
  [2] fopen(phar://D/n36.tar/x.txt): Failed to open stream: Cannot create phar 'D/n36.tar', file extension (or combination) not recognised or the directory does not exist
  on disk: no
.tar/x.txt [w+]
  [2] fopen(phar://D/n37.tar/x.txt): Failed to open stream: Cannot create phar 'D/n37.tar', file extension (or combination) not recognised or the directory does not exist
  on disk: no
.tar/x.txt [a]
  [2] fopen(phar://D/n38.tar/x.txt): Failed to open stream: phar error: open mode append not supported
  on disk: no
.tar/x.txt [x]
  [2] fopen(phar://D/n39.tar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n39.tar/x.txt"
  on disk: no
.tar/x.txt [c+]
  [2] fopen(phar://D/n40.tar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n40.tar/x.txt"
  on disk: no
/x.txt [r]
  [2] fopen(phar://D/n41/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n41/x.txt"
  on disk: no
/x.txt [r+]
  [2] fopen(phar://D/n42/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n42/x.txt"
  on disk: no
/x.txt [rb+]
  [2] fopen(phar://D/n43/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n43/x.txt"
  on disk: no
/x.txt [w]
  [2] fopen(phar://D/n44/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n44/x.txt"
  on disk: no
/x.txt [w+]
  [2] fopen(phar://D/n45/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n45/x.txt"
  on disk: no
/x.txt [a]
  [2] fopen(phar://D/n46/x.txt): Failed to open stream: phar error: open mode append not supported
  on disk: no
/x.txt [x]
  [2] fopen(phar://D/n47/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n47/x.txt"
  on disk: no
/x.txt [c+]
  [2] fopen(phar://D/n48/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n48/x.txt"
  on disk: no
=== phar.readonly=1
e.phar/x.txt [r]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
e.phar/x.txt [r+]
  [2] fopen(phar://D/c50.phar/x.txt): Failed to open stream: phar error: write operations disabled by the php.ini setting phar.readonly
  on disk: yes
e.phar/x.txt [rb+]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
e.phar/x.txt [w]
  [2] fopen(phar://D/c52.phar/x.txt): Failed to open stream: phar error: write operations disabled by the php.ini setting phar.readonly
  on disk: yes
e.phar/x.txt [w+]
  [2] fopen(phar://D/c53.phar/x.txt): Failed to open stream: phar error: write operations disabled by the php.ini setting phar.readonly
  on disk: yes
e.phar/x.txt [a]
  [2] fopen(phar://D/c54.phar/x.txt): Failed to open stream: phar error: open mode append not supported
  on disk: yes
e.phar/x.txt [x]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
e.phar/x.txt [c+]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
e.phar/new.txt [r]
  [2] fopen(phar://D/c57.phar/new.txt): Failed to open stream: phar error: "new.txt" is not a file in phar "D/c57.phar"
  on disk: yes
e.phar/new.txt [r+]
  [2] fopen(phar://D/c58.phar/new.txt): Failed to open stream: phar error: write operations disabled by the php.ini setting phar.readonly
  on disk: yes
e.phar/new.txt [rb+]
  [2] fopen(phar://D/c59.phar/new.txt): Failed to open stream: phar error: "new.txt" is not a file in phar "D/c59.phar"
  on disk: yes
e.phar/new.txt [w]
  [2] fopen(phar://D/c60.phar/new.txt): Failed to open stream: phar error: write operations disabled by the php.ini setting phar.readonly
  on disk: yes
e.phar/new.txt [w+]
  [2] fopen(phar://D/c61.phar/new.txt): Failed to open stream: phar error: write operations disabled by the php.ini setting phar.readonly
  on disk: yes
e.phar/new.txt [a]
  [2] fopen(phar://D/c62.phar/new.txt): Failed to open stream: phar error: open mode append not supported
  on disk: yes
e.phar/new.txt [x]
  [2] fopen(phar://D/c63.phar/new.txt): Failed to open stream: phar error: "new.txt" is not a file in phar "D/c63.phar"
  on disk: yes
e.phar/new.txt [c+]
  [2] fopen(phar://D/c64.phar/new.txt): Failed to open stream: phar error: "new.txt" is not a file in phar "D/c64.phar"
  on disk: yes
e.tar/x.txt [r]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
e.tar/x.txt [r+]
  [2] fopen(phar://D/c66.tar/x.txt): Failed to open stream: phar error: write operations disabled by the php.ini setting phar.readonly
  on disk: yes
e.tar/x.txt [rb+]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
e.tar/x.txt [w]
  [2] fopen(phar://D/c68.tar/x.txt): Failed to open stream: phar error: write operations disabled by the php.ini setting phar.readonly
  on disk: yes
e.tar/x.txt [w+]
  [2] fopen(phar://D/c69.tar/x.txt): Failed to open stream: phar error: write operations disabled by the php.ini setting phar.readonly
  on disk: yes
e.tar/x.txt [a]
  [2] fopen(phar://D/c70.tar/x.txt): Failed to open stream: phar error: open mode append not supported
  on disk: yes
e.tar/x.txt [x]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
e.tar/x.txt [c+]
  [8] fwrite(): Write of 2 bytes failed with errno=9 Bad file descriptor
bool(false)
  now: 'hello'
  on disk: yes
.phar/x.txt [r]
  [2] fopen(phar://D/n73.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n73.phar/x.txt"
  on disk: no
.phar/x.txt [r+]
  [2] fopen(phar://D/n74.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n74.phar/x.txt"
  on disk: no
.phar/x.txt [rb+]
  [2] fopen(phar://D/n75.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n75.phar/x.txt"
  on disk: no
.phar/x.txt [w]
  [2] fopen(phar://D/n76.phar/x.txt): Failed to open stream: phar error: write operations disabled by the php.ini setting phar.readonly
  on disk: no
.phar/x.txt [w+]
  [2] fopen(phar://D/n77.phar/x.txt): Failed to open stream: phar error: write operations disabled by the php.ini setting phar.readonly
  on disk: no
.phar/x.txt [a]
  [2] fopen(phar://D/n78.phar/x.txt): Failed to open stream: phar error: open mode append not supported
  on disk: no
.phar/x.txt [x]
  [2] fopen(phar://D/n79.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n79.phar/x.txt"
  on disk: no
.phar/x.txt [c+]
  [2] fopen(phar://D/n80.phar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n80.phar/x.txt"
  on disk: no
.tar/x.txt [r]
  [2] fopen(phar://D/n81.tar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n81.tar/x.txt"
  on disk: no
.tar/x.txt [r+]
  [2] fopen(phar://D/n82.tar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n82.tar/x.txt"
  on disk: no
.tar/x.txt [rb+]
  [2] fopen(phar://D/n83.tar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n83.tar/x.txt"
  on disk: no
.tar/x.txt [w]
  [2] fopen(phar://D/n84.tar/x.txt): Failed to open stream: phar error: write operations disabled by the php.ini setting phar.readonly
  on disk: no
.tar/x.txt [w+]
  [2] fopen(phar://D/n85.tar/x.txt): Failed to open stream: phar error: write operations disabled by the php.ini setting phar.readonly
  on disk: no
.tar/x.txt [a]
  [2] fopen(phar://D/n86.tar/x.txt): Failed to open stream: phar error: open mode append not supported
  on disk: no
.tar/x.txt [x]
  [2] fopen(phar://D/n87.tar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n87.tar/x.txt"
  on disk: no
.tar/x.txt [c+]
  [2] fopen(phar://D/n88.tar/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n88.tar/x.txt"
  on disk: no
/x.txt [r]
  [2] fopen(phar://D/n89/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n89/x.txt"
  on disk: no
/x.txt [r+]
  [2] fopen(phar://D/n90/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n90/x.txt"
  on disk: no
/x.txt [rb+]
  [2] fopen(phar://D/n91/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n91/x.txt"
  on disk: no
/x.txt [w]
  [2] fopen(phar://D/n92/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n92/x.txt"
  on disk: no
/x.txt [w+]
  [2] fopen(phar://D/n93/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n93/x.txt"
  on disk: no
/x.txt [a]
  [2] fopen(phar://D/n94/x.txt): Failed to open stream: phar error: open mode append not supported
  on disk: no
/x.txt [x]
  [2] fopen(phar://D/n95/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n95/x.txt"
  on disk: no
/x.txt [c+]
  [2] fopen(phar://D/n96/x.txt): Failed to open stream: phar error: invalid url or non-existent phar "phar://D/n96/x.txt"
  on disk: no
=== positions
int(0)
string(5) "ABllo"
int(-1)
int(5)
string(6) "ABlloZ"
int(0)
string(2) "AB"
int(-1)
int(2)
string(3) "ABZ"
=== no entry
  [2] fopen(phar://D/root.phar): Failed to open stream: phar error: file "" in phar "D/root.phar" must not be empty
  [2] fopen(phar://D/e.phar/): Failed to open stream: phar error: file "" in phar "D/e.phar" must not be empty
bool(false)
bool(false)
bool(false)
=== data archive already open
  [2] fopen(phar://D/e.tar/x.txt): Failed to open stream: Cannot create phar 'D/e.tar', file extension (or combination) not recognised or the directory does not exist
bool(false)
  [2] file_put_contents(phar://D/e.tar/x.txt): Failed to open stream: phar error: open mode append not supported
bool(false)
