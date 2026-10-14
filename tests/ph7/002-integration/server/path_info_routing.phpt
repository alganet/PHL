--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server routes a path through the script it names, as PATH_INFO
--DESCRIPTION--
The longest prefix of the request path that names something under the
document root answers it, and what is left becomes PATH_INFO: /t.php/a/b runs
t.php. A directory answers with its index.php, else its index.html, so an
unknown path falls back to the nearest directory above it with an index, and
404s when that one has none. A static file answers the same way. PHP_SELF is
SCRIPT_NAME followed by PATH_INFO, and PATH_INFO is absent when nothing is
left over. Errors are compared by status only.
--SKIPIF--
<?php
$fp = popen("curl --version 2>/dev/null", "r");
$out = fgets($fp);
fclose($fp);
if (strlen($out) == 0) { echo "skip curl not available"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvroute_' . getmypid();
require __DIR__ . '/free_port.inc';
$port = phpt_free_port(19300);
$script = '<?php echo $_SERVER["SCRIPT_NAME"], " [", $_SERVER["PATH_INFO"] ?? "-", "] ", $_SERVER["PHP_SELF"], " ", basename($_SERVER["SCRIPT_FILENAME"]), "\n";';
foreach (['', '/sub', '/html', '/empty', '/withindex'] as $d) mkdir($tmpdir . $d);
file_put_contents("$tmpdir/t.php", $script);
file_put_contents("$tmpdir/sub/index.php", $script);
file_put_contents("$tmpdir/withindex/index.php", $script);
file_put_contents("$tmpdir/html/index.html", "HTML\n");
file_put_contents("$tmpdir/a.css", "css\n");

$fp = popen('"' . $phl . '" -S localhost:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);

foreach (['/t.php', '/t.php/a/b', '/t.php/a/b?x=1', '/t.php/', '/sub', '/sub/', '/sub/x/y',
          '/sub/index.php/q', '/withindex/nope/deeper', '/nope', '/a.css', '/a.css/x', '/empty/',
          '/empty/x', '/html/', '/html/z'] as $u) {
    $fp2 = popen('curl -s -i --max-time 10 "http://localhost:' . $port . $u . '" 2>/dev/null', 'r');
    $out = '';
    while (!feof($fp2)) { $out .= fgets($fp2); }
    fclose($fp2);
    [$head, $body] = explode("\r\n\r\n", $out, 2) + [1 => ''];
    $status = explode(' ', $head)[1] ?? '?';
    echo "$u: $status", $status === '200' ? ' ' . trim($body) : '', "\n";
}

popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
foreach (['t.php', 'sub/index.php', 'withindex/index.php', 'html/index.html', 'a.css'] as $f) unlink("$tmpdir/$f");
foreach (['/sub', '/html', '/empty', '/withindex', ''] as $d) rmdir($tmpdir . $d);
?>
--EXPECT--
/t.php: 200 /t.php [-] /t.php t.php
/t.php/a/b: 200 /t.php [/a/b] /t.php/a/b t.php
/t.php/a/b?x=1: 200 /t.php [/a/b] /t.php/a/b t.php
/t.php/: 200 /t.php [/] /t.php/ t.php
/sub: 200 /sub/index.php [-] /sub/index.php index.php
/sub/: 200 /sub/index.php [-] /sub/index.php index.php
/sub/x/y: 200 /sub/index.php [/x/y] /sub/index.php/x/y index.php
/sub/index.php/q: 200 /sub/index.php [/q] /sub/index.php/q index.php
/withindex/nope/deeper: 200 /withindex/index.php [/nope/deeper] /withindex/index.php/nope/deeper index.php
/nope: 404
/a.css: 200 css
/a.css/x: 200 css
/empty/: 404
/empty/x: 404
/html/: 200 HTML
/html/z: 200 HTML
