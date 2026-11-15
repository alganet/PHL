--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: a router's $_SERVER names the resource the request names
--DESCRIPTION--
php builds the request's $_SERVER for the resource the request names, and
the router runs inside that request: for a target found -- a script, a
static file, a directory's index -- SCRIPT_FILENAME, SCRIPT_NAME, PHP_SELF
and PATH_INFO are the target's; for one not found SCRIPT_FILENAME is the
router as the command line wrote it and SCRIPT_NAME and PHP_SELF are the
request's path.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$phl = realpath($phl) ?: $phl;   /* the server starts from the document root */
$tmpdir = sys_get_temp_dir() . '/phl_srvrouter_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
mkdir("$tmpdir/sub");
mkdir("$tmpdir/emptydir");
file_put_contents("$tmpdir/router.php", <<<'PHP'
<?php
$root = $_SERVER['DOCUMENT_ROOT'];
echo json_encode([$_SERVER['SCRIPT_NAME'] ?? '-', str_replace($root, '<root>', $_SERVER['SCRIPT_FILENAME'] ?? '-'),
    $_SERVER['PHP_SELF'] ?? '-', $_SERVER['PATH_INFO'] ?? '-'], JSON_UNESCAPED_SLASHES), "\n";
return true;
PHP);
file_put_contents("$tmpdir/s.php", "<?php echo 'script';\n");
file_put_contents("$tmpdir/sub/index.php", "<?php echo 'index';\n");
file_put_contents("$tmpdir/a.txt", "static\n");
$port = phpt_free_port(22250, 50);
$fp = popen('cd "' . $tmpdir . '" && "' . $phl . '" -n -S 127.0.0.1:' . $port . ' router.php >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 100; $t++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($probe !== false) { fclose($probe); break; }
    usleep(100000);
}
foreach (['/nope', '/nope/deeper', '/emptydir/', '/s.php', '/s.php/a/b', '/a.txt/x', '/', '/sub', '/s%2ephp', '/router.php'] as $path) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, "GET $path HTTP/1.1\r\nHost: localhost\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    echo "$path: ", substr($out, strpos($out, "\r\n\r\n") + 4);
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
foreach (['router.php', 's.php', 'sub/index.php', 'a.txt'] as $f) {
    unlink("$tmpdir/$f");
}
rmdir("$tmpdir/sub");
rmdir("$tmpdir/emptydir");
rmdir($tmpdir);
?>
--EXPECT--
/nope: ["/nope","router.php","/nope","-"]
/nope/deeper: ["/nope/deeper","router.php","/nope/deeper","-"]
/emptydir/: ["/emptydir/","router.php","/emptydir/","-"]
/s.php: ["/s.php","<root>/s.php","/s.php","-"]
/s.php/a/b: ["/s.php","<root>/s.php","/s.php/a/b","/a/b"]
/a.txt/x: ["/a.txt","<root>/a.txt","/a.txt/x","/x"]
/: ["/","router.php","/","-"]
/sub: ["/sub/index.php","<root>/sub/index.php","/sub/index.php","-"]
/s%2ephp: ["/s.php","<root>/s.php","/s.php","-"]
/router.php: ["/router.php","<root>/router.php","/router.php","-"]