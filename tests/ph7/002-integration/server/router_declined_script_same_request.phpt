--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: the script a router declines runs in the router's request
--DESCRIPTION--
When a router returns false for a script, php runs that script next in the
same request, as a primary script from its own directory: it sees the
router's variables, functions, constants, headers and exception handler,
get_included_files() lists both, output and headers-sent state carry on,
and a compile error in it is said as one (not a ParseError the router's
handler could catch).
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$phl = realpath($phl) ?: $phl;   /* the server starts from the document root */
$tmpdir = sys_get_temp_dir() . '/phl_srvdecline_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
mkdir("$tmpdir/sub");
file_put_contents("$tmpdir/router.php", <<<'PHP'
<?php
$fromRouter = 'yes';
function routerFn() { return 'fn'; }
define('RC', 1);
header('X-From-Router: 1');
set_exception_handler(function ($e) { echo "handler:", $e->getMessage(), "\n"; });
if ($_SERVER['REQUEST_URI'] === '/out.php') { echo "router-out\n"; }
return false;
PHP);
file_put_contents("$tmpdir/s.php", "<?php echo json_encode([\$fromRouter ?? null, function_exists('routerFn'), defined('RC'), "
    . "preg_grep('/^X-From/', headers_list()), array_map('basename', get_included_files()), __FILE__ === \$_SERVER['SCRIPT_FILENAME']]), \"\\n\";\n");
file_put_contents("$tmpdir/out.php", "<?php echo \"script-out\\n\";\n");
file_put_contents("$tmpdir/ex.php", "<?php throw new Exception('boom');\n");
file_put_contents("$tmpdir/bad.php", "<?php echo \"x\" \"y\";\n");
file_put_contents("$tmpdir/redecl.php", "<?php function routerFn() {}\n");
file_put_contents("$tmpdir/sub/cwd.php", "<?php echo basename(getcwd()), \"\\n\";\n");
$port = phpt_free_port(22300, 50);
$fp = popen('cd "' . $tmpdir . '" && "' . $phl . '" -n -d display_errors=1 -d log_errors=0 -d html_errors=0 -S 127.0.0.1:'
    . $port . ' router.php >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 100; $t++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($probe !== false) { fclose($probe); break; }
    usleep(100000);
}
foreach (['/s.php', '/out.php', '/ex.php', '/bad.php', '/redecl.php', '/sub/cwd.php'] as $path) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, "GET $path HTTP/1.1\r\nHost: localhost\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    [$head, $body] = explode("\r\n\r\n", $out, 2) + [1 => ''];
    $body = str_replace($tmpdir, '%DIR%', trim($body));
    echo "$path: ", strtok($head, "\r\n"), preg_match('/^X-From-Router:/mi', $head) ? ' +router-header' : '', "\n", $body, "\n";
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
foreach (['router.php', 's.php', 'out.php', 'ex.php', 'bad.php', 'redecl.php', 'sub/cwd.php'] as $f) {
    unlink("$tmpdir/$f");
}
rmdir("$tmpdir/sub");
rmdir($tmpdir);
?>
--EXPECT--
/s.php: HTTP/1.1 200 OK +router-header
["yes",true,true,{"1":"X-From-Router: 1"},["router.php","s.php"],true]
/out.php: HTTP/1.1 200 OK +router-header
router-out
script-out
/ex.php: HTTP/1.1 200 OK +router-header
handler:boom
/bad.php: HTTP/1.1 200 OK +router-header
Parse error: syntax error, unexpected double-quoted string "y", expecting "," or ";" in %DIR%/bad.php on line 1
/redecl.php: HTTP/1.1 200 OK +router-header
Fatal error: Cannot redeclare function routerFn() (previously declared in %DIR%/router.php:3) in %DIR%/redecl.php on line 1
Stack trace:
#0 {main}
/sub/cwd.php: HTTP/1.1 200 OK +router-header
sub