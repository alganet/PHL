--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/phar: a directory the entry names imply opens through PharFileInfo and offsetGet()
--DESCRIPTION--
An archive's directories are mostly implied by its entry names, and php opens
one through the PharFileInfo constructor as it opens a real entry. offsetGet()
asks with the name exactly as given, refusing what php's path check refuses,
and then constructs its PharFileInfo from the entry's url, so it shares the
constructor's refusals. Every refusal of the constructor is a
RuntimeException, a second construction is refused, and offsetExists() also
asks with the name as given. An implied directory was never read, so its CRC
was never checked.
--FILE--
<?php
$f = sys_get_temp_dir() . '/phlt-pharimpl-' . getmypid() . '.tar';
@unlink($f);
function rel($s) {
    global $f;
    $real = realpath(dirname($f)) . '/' . basename($f);
    return str_replace([strtr($real, '\\', '/'), $real, strtr($f, '\\', '/'), $f], 'T', $s);
}
function show($i) {
    return get_class($i) . ' ' . $i->getFilename() . ' ' . rel($i->getPathname())
        . ($i->isDir() ? ' dir' : '') . ($i->isFile() ? ' file' : '')
        . ' crc=' . var_export($i->isCRCChecked(), true);
}
$p = new PharData($f);
$p['a.txt'] = 'A';
$p['sub/b.txt'] = 'B';
$p['sub/deep/c.txt'] = 'C';
$p->addEmptyDir('e');
unset($p);
$names = ['a.txt', 'nope', 'sub', 'sub/', '/sub', 'sub/deep', 'sub/deep/', 'su', '', '/',
    'e', 'e/', 'a.txt/', '../a.txt', './a.txt', 'sub//b.txt', 'sub/../a.txt', 'sub/.',
    '.', '..', 'a*b', '.phar', '.phar/stub.php'];
foreach ($names as $e) {
    try {
        echo "new '$e': ", show(new PharFileInfo("phar://$f/$e")), "\n";
    } catch (Throwable $t) {
        echo "new '$e': ", get_class($t), ': ', rel($t->getMessage()), "\n";
    }
}
$missing = dirname($f) . '/phlt-missing.tar';
foreach (["phar://$f", 'phar://', 'file:///x.tar/a.txt', "phar://$missing/a"] as $u) {
    try {
        echo 'url: ', show(new PharFileInfo($u)), "\n";
    } catch (Throwable $t) {
        echo 'url: ', get_class($t), ': ', str_replace($missing, 'M', rel($t->getMessage())), "\n";
    }
}
/* A `?` ends the name the lookup asks for; the object keeps the url. */
$i = new PharFileInfo("phar://$f/a.txt?q");
echo '?: ', $i->getFilename(), ' ', var_export($i->isDir(), true), "\n";
try {
    $i = new PharFileInfo("phar://$f/sub");
    $i->__construct("phar://$f/a.txt");
} catch (Throwable $t) {
    echo 'twice: ', get_class($t), ': ', $t->getMessage(), "\n";
}
$p = new PharData($f);
foreach ($names as $e) {
    echo "isset '$e': ", var_export(isset($p[$e]), true), "\n";
    try {
        echo "get '$e': ", show($p[$e]), "\n";
    } catch (Throwable $t) {
        echo "get '$e': ", get_class($t), ': ', rel($t->getMessage()), "\n";
    }
}
unset($p, $i);
Phar::unlinkArchive($f);
?>
--EXPECT--
new 'a.txt': PharFileInfo a.txt phar://T/a.txt file crc=true
new 'nope': new 'nope': RuntimeException: Cannot access phar file entry '/nope' in archive 'T'
new 'sub': PharFileInfo sub phar://T/sub dir crc=false
new 'sub/': PharFileInfo sub phar://T/sub dir crc=false
new '/sub': new '/sub': RuntimeException: Cannot access phar file entry '//sub' in archive 'T', phar error: invalid path "//sub" contains double slash
new 'sub/deep': PharFileInfo deep phar://T/sub/deep dir crc=false
new 'sub/deep/': PharFileInfo deep phar://T/sub/deep dir crc=false
new 'su': new 'su': RuntimeException: Cannot access phar file entry '/su' in archive 'T'
new '': new '': RuntimeException: Cannot access phar file entry '/' in archive 'T'
new '/': new '/': RuntimeException: Cannot access phar file entry '/' in archive 'T'
new 'e': PharFileInfo e phar://T/e dir crc=true
new 'e/': PharFileInfo e phar://T/e dir crc=true
new 'a.txt/': PharFileInfo a.txt phar://T/a.txt file crc=true
new '../a.txt': PharFileInfo a.txt phar://T/../a.txt file crc=true
new './a.txt': PharFileInfo a.txt phar://T/./a.txt file crc=true
new 'sub//b.txt': PharFileInfo b.txt phar://T/sub//b.txt file crc=true
new 'sub/../a.txt': PharFileInfo a.txt phar://T/sub/../a.txt file crc=true
new 'sub/.': PharFileInfo . phar://T/sub/. dir crc=false
new '.': new '.': RuntimeException: Cannot access phar file entry '/' in archive 'T'
new '..': new '..': RuntimeException: Cannot access phar file entry '/' in archive 'T'
new 'a*b': new 'a*b': RuntimeException: Cannot access phar file entry '/a*b' in archive 'T', phar error: invalid path "/a*b" contains star
new '.phar': new '.phar': RuntimeException: Cannot access phar file entry '/.phar' in archive 'T', phar error: cannot directly access magic ".phar" directory or files within it
new '.phar/stub.php': new '.phar/stub.php': RuntimeException: Cannot access phar file entry '/.phar/stub.php' in archive 'T', phar error: cannot directly access magic ".phar" directory or files within it
url: url: RuntimeException: Cannot access phar file entry '/' in archive 'T'
url: url: RuntimeException: 'phar://' is not a valid phar archive URL (must have at least phar://filename.phar)
url: url: RuntimeException: 'file:///x.tar/a.txt' is not a valid phar archive URL (must have at least phar://filename.phar)
url: url: RuntimeException: 'phar://M/a' is not a valid phar archive URL (must have at least phar://filename.phar)
?: a.txt?q false
twice: BadMethodCallException: Cannot call constructor twice
isset 'a.txt': true
get 'a.txt': PharFileInfo a.txt phar://T/a.txt file crc=true
isset 'nope': false
get 'nope': get 'nope': BadMethodCallException: Entry nope does not exist
isset 'sub': true
get 'sub': PharFileInfo sub phar://T/sub dir crc=false
isset 'sub/': false
get 'sub/': PharFileInfo sub phar://T/sub dir crc=false
isset '/sub': false
get '/sub': get '/sub': RuntimeException: Cannot access phar file entry '//sub' in archive 'T', phar error: invalid path "//sub" contains double slash
isset 'sub/deep': true
get 'sub/deep': PharFileInfo deep phar://T/sub/deep dir crc=false
isset 'sub/deep/': false
get 'sub/deep/': PharFileInfo deep phar://T/sub/deep dir crc=false
isset 'su': false
get 'su': get 'su': BadMethodCallException: Entry su does not exist
isset '': false
get '': get '': BadMethodCallException: Entry  does not exist
isset '/': false
get '/': get '/': BadMethodCallException: Entry / does not exist
isset 'e': true
get 'e': PharFileInfo e phar://T/e dir crc=true
isset 'e/': false
get 'e/': PharFileInfo e phar://T/e dir crc=true
isset 'a.txt/': false
get 'a.txt/': PharFileInfo a.txt phar://T/a.txt file crc=true
isset '../a.txt': false
get '../a.txt': get '../a.txt': BadMethodCallException: Entry ../a.txt does not exist
isset './a.txt': false
get './a.txt': get './a.txt': BadMethodCallException: Entry ./a.txt does not exist
isset 'sub//b.txt': false
get 'sub//b.txt': get 'sub//b.txt': BadMethodCallException: Entry sub//b.txt does not exist, phar error: invalid path "sub//b.txt" contains double slash
isset 'sub/../a.txt': false
get 'sub/../a.txt': get 'sub/../a.txt': BadMethodCallException: Entry sub/../a.txt does not exist, phar error: invalid path "sub/../a.txt" contains upper directory reference
isset 'sub/.': false
get 'sub/.': get 'sub/.': BadMethodCallException: Entry sub/. does not exist, phar error: invalid path "sub/." contains current directory reference
isset '.': false
get '.': get '.': BadMethodCallException: Entry . does not exist, phar error: invalid path "." contains current directory reference
isset '..': false
get '..': get '..': BadMethodCallException: Entry .. does not exist, phar error: invalid path ".." contains upper directory reference
isset 'a*b': false
get 'a*b': get 'a*b': BadMethodCallException: Entry a*b does not exist, phar error: invalid path "a*b" contains star
isset '.phar': false
get '.phar': get '.phar': BadMethodCallException: Entry .phar does not exist
isset '.phar/stub.php': false
get '.phar/stub.php': get '.phar/stub.php': BadMethodCallException: Entry .phar/stub.php does not exist
