--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: $_GET, $_POST and $_COOKIE are parsed as php parses them
--DESCRIPTION--
php's php_default_treat_data: the query string fills $_GET whatever the method,
names with brackets make nested arrays and a dot or a space in a base name
becomes `_`; a cookie's name is not url-decoded while its value is raw-decoded
(a `+` stays a plus), and the first of two cookies with one name wins.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvparse_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/i.php", "<?php echo json_encode([\$_GET, \$_POST, \$_COOKIE, \$_SERVER['QUERY_STRING'] ?? null]), \"\\n\";\n");
$port = phpt_free_port(20790);
$fp = popen('"' . $phl . '" -n -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);
$body = 'k[x]=p1&k[z]=p3&arr[]=1&a.b=1&q=a+b';
$requests = [
    "GET /i.php?x=1&x=2&y[]=a&y[]=b&z%5B1%5D=q&a+b=2&n[a][b][]=9 HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n",
    "POST /i.php?k[x]=g1&s=a+b%20c HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n"
        . "Cookie: k[x]=c1; k[y]=c2; sp ace=1; d.ot=2; dup=first; dup=second; =noname; plus=a+b%20c; en%41c=1\r\n"
        . "Content-Type: application/x-www-form-urlencoded\r\nContent-Length: " . strlen($body) . "\r\n\r\n" . $body,
];
foreach ($requests as $req) {
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, $req);
    $out = stream_get_contents($s);
    fclose($s);
    echo substr($out, strpos($out, "\r\n\r\n") + 4);
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/i.php");
rmdir($tmpdir);
?>
--EXPECT--
[{"x":"2","y":["a","b"],"z":{"1":"q"},"a_b":"2","n":{"a":{"b":["9"]}}},[],[],"x=1&x=2&y[]=a&y[]=b&z%5B1%5D=q&a+b=2&n[a][b][]=9"]
[{"k":{"x":"g1"},"s":"a b c"},{"k":{"x":"p1","z":"p3"},"arr":["1"],"a_b":"1","q":"a b"},{"k":{"x":"c1","y":"c2"},"sp_ace":"1","d_ot":"2","dup":"first","plus":"a+b c","en%41c":"1"},"k[x]=g1&s=a+b%20c"]
