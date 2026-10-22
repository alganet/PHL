--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A resource is numbered when it is made, and every stream php opens takes a number, handed out or not
--DESCRIPTION--
php's CLI registers STDIN, STDOUT and STDERR as resources 1, 2 and 3 before the
script runs. The first opener given no context brings the default context into
being as the next resource, and every stream after it -- one a builtin opens,
reads and closes included -- takes the next number. PHL numbered a resource the
first time something asked about it, so the order of the asking decided the ids.
--FILE--
<?php
// Asked in reverse: the standard handles were numbered at start-up.
echo "stderr ", (int)STDERR, " stdout ", (int)STDOUT, " stdin ", (int)STDIN, "\n";
// Two streams made before either is asked: the later one has the later id, and
// the first opener brought the default context into being in between.
$a = fopen(__FILE__, 'r');
$b = fopen('php://memory', 'r');
echo "b ", get_resource_id($b), " a ", (int)$a, "\n";
echo "default context ", (int)stream_context_get_default(), "\n";
$c = stream_context_create();
$m = fopen('php://memory', 'r+');
var_dump($m, $c);
echo "string ", strval($a), "\n";
// A closed and dropped stream's number is never handed out again.
$seen = [];
for ($i = 0; $i < 4; $i++) {
    $f = fopen('php://memory', 'w');
    $seen[] = (int)$f;
    fclose($f);
    unset($f);
}
echo implode(' ', $seen), "\n";

// How many numbers each call uses up, read off the gap between two probes.
$d = sys_get_temp_dir() . '/phl_resnum_' . getmypid();
@mkdir($d);
file_put_contents("$d/i.php", '<?php return 1;');
file_put_contents("$d/j.php", "<?php return 2;");
file_put_contents("$d/x.ini", "a=1\n");
file_put_contents("$d/x.xml", "<a/>");
$z = new ZipArchive();
$z->open("$d/z.zip", ZipArchive::CREATE);
$z->addFromString('a.txt', 'b');
$z->close();
class PassThrough extends php_user_filter {
    function filter($in, $out, &$consumed, $closing): int {
        while ($b = stream_bucket_make_writeable($in)) {
            $consumed += $b->datalen;
            stream_bucket_append($out, $b);
        }
        return PSFS_PASS_ON;
    }
}
stream_filter_register('pass.through', 'PassThrough');
function gap() {
    static $last = null;
    $n = (int)fopen('php://memory', 'r');
    $r = $last === null ? 0 : $n - $last - 1;
    $last = $n;
    return $r;
}
gap();
$rows = [
    // A builtin that opens a stream, reads it and closes it.
    'file_get_contents'   => fn() => file_get_contents("$d/i.php"),
    'file_put_contents'   => fn() => file_put_contents("$d/o.txt", 'x'),
    'file'                => fn() => file("$d/i.php"),
    'copy'                => fn() => copy("$d/i.php", "$d/o2.txt"),
    'md5_file'            => fn() => md5_file("$d/i.php"),
    'parse_ini_file'      => fn() => parse_ini_file("$d/x.ini"),
    'simplexml_load_file' => fn() => simplexml_load_file("$d/x.xml"),
    'include'             => fn() => include "$d/i.php",
    // The second _once of a file resolves the path and opens nothing.
    'require_once'        => fn() => require_once "$d/j.php",
    'require_once again'  => fn() => require_once "$d/j.php",
    // Directory streams, and the one a DirectoryIterator keeps to itself.
    'scandir'             => fn() => scandir($d),
    'opendir'             => function () use ($d) { closedir(opendir($d)); },
    'DirectoryIterator'   => fn() => new DirectoryIterator($d),
    'SplFileObject'       => fn() => new SplFileObject("$d/i.php"),
    // php's temp-stream wrapper opens an inner memory stream right after itself.
    'php://temp'          => fn() => fopen('php://temp', 'r+'),
    'SplTempFileObject'   => fn() => new SplTempFileObject(),
    'data://'             => fn() => file_get_contents('data://text/plain,abc'),
    // The filter wrapper hands back the stream it opened.
    'php://filter'        => fn() => file_get_contents("php://filter/read=string.rot13/resource=$d/i.php"),
    // libzip and iptcembed() read their files with stdio: no php stream at all.
    'ZipArchive::open'    => function () use ($d) { $z = new ZipArchive(); $z->open("$d/z.zip"); $z->close(); },
    'zip:// stream'       => fn() => file_get_contents("zip://$d/z.zip#a.txt"),
    'iptcembed'           => fn() => iptcembed('', "$d/i.php"),
    // A user filter: each filter() call gets a fresh pair of brigades, and each
    // bucket it takes out is a resource of its own.
    'a user filter'       => function () {
        $t = fopen('php://memory', 'w+');
        stream_filter_append($t, 'pass.through', STREAM_FILTER_WRITE);
        fwrite($t, 'a');
        fwrite($t, 'b');
        fclose($t);
    },
    'stream_context_create' => fn() => stream_context_create(),
    'a failed open'       => fn() => @fopen("$d/missing", 'r'),
    'file_exists'         => fn() => file_exists("$d/i.php"),
];
foreach ($rows as $k => $fn) {
    $fn();
    echo str_pad($k, 22), gap(), "\n";
}
foreach (['i.php', 'j.php', 'x.ini', 'x.xml', 'z.zip', 'o.txt', 'o2.txt'] as $f) {
    unlink("$d/$f");
}
rmdir($d);
?>
--EXPECT--
stderr 3 stdout 2 stdin 1
b 6 a 5
default context 4
resource(8) of type (stream)
resource(7) of type (stream-context)
string Resource id #5
9 10 11 12
file_get_contents     1
file_put_contents     1
file                  1
copy                  2
md5_file              1
parse_ini_file        1
simplexml_load_file   1
include               1
require_once          1
require_once again    0
scandir               1
opendir               1
DirectoryIterator     1
SplFileObject         1
php://temp            2
SplTempFileObject     2
data://               2
php://filter          1
ZipArchive::open      0
zip:// stream         1
iptcembed             0
a user filter         10
stream_context_create 1
a failed open         0
file_exists           0
