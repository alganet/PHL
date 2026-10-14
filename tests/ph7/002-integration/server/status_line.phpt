--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server writes php's status line
--DESCRIPTION--
A status line the script sets with header("HTTP/...") goes out as written
(less trailing whitespace, as every header loses), and its code is php's
reading of it: the number after the first space not followed by another. A
later CHANGE of code drops it -- header()'s own code argument, the 302 a
Location header implies -- while http_response_code() keeps it. Otherwise the
line is the request's HTTP version, the code and php's reason phrase, with
"Unknown Status Code" for a code php has no phrase for.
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
$tmpdir = sys_get_temp_dir() . '/phl_srvstatus_' . getmypid();
require __DIR__ . '/free_port.inc';
$port = phpt_free_port(19500);
mkdir($tmpdir);
file_put_contents("$tmpdir/s.php", <<<'PHP'
<?php
switch ($_GET['c'] ?? '') {
case 'a': header("HTTP/1.0 403 Access Denied"); break;
case 'b': header("HTTP/1.1 404"); break;
case 'c': header("HTTP/2 299 Odd"); break;
case 'd': header("HTTP/1.0 403 Access Denied"); http_response_code(404); echo http_response_code(); break;
case 'e': header("HTTP/1.0 200 Fine"); header("Location: /x"); break;
case 'f': header("HTTP/1.0 403 Access Denied"); header("X-A: 1", true, 410); break;
case 'g': header("http/1.0 451 lower"); echo http_response_code(); break;
case 'h': header("HTTP/1.0  503   Spaced  "); echo http_response_code(); break;
case 'i': header("HTTP/1.0 999 Big"); break;
case 'j': header("HTTP/1.0 403 Same"); header("X-B: 1", true, 403); break;
default: http_response_code((int)$_GET['c']);
}
PHP);

$fp = popen('"' . $phl . '" -S localhost:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);

$cases = ['a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 200, 202, 206, 303, 308, 402, 406, 418, 426, 451, 507, 511, 299, 103];
foreach (['1.1' => $cases, '1.0' => ['a', 404, 299]] as $ver => $list) {
    foreach ($list as $c) {
        $s = fsockopen('localhost', $port, $errno, $errstr, 5);
        fwrite($s, "GET /s.php?c=$c HTTP/$ver\r\nHost: localhost\r\nConnection: close\r\n\r\n");
        $out = stream_get_contents($s);
        fclose($s);
        [$head, $body] = explode("\r\n\r\n", $out, 2) + [1 => ''];
        echo "$ver $c: ", strtok($head, "\r\n"), $body === '' ? '' : " | $body", "\n";
    }
}

popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/s.php");
rmdir($tmpdir);
?>
--EXPECT--
1.1 a: HTTP/1.0 403 Access Denied
1.1 b: HTTP/1.1 404
1.1 c: HTTP/2 299 Odd
1.1 d: HTTP/1.0 403 Access Denied | 404
1.1 e: HTTP/1.1 302 Found
1.1 f: HTTP/1.1 410 Gone
1.1 g: http/1.0 451 lower | 451
1.1 h: HTTP/1.0  503   Spaced | 503
1.1 i: HTTP/1.0 999 Big
1.1 j: HTTP/1.0 403 Same
1.1 200: HTTP/1.1 200 OK
1.1 202: HTTP/1.1 202 Accepted
1.1 206: HTTP/1.1 206 Partial Content
1.1 303: HTTP/1.1 303 See Other
1.1 308: HTTP/1.1 308 Permanent Redirect
1.1 402: HTTP/1.1 402 Payment Required
1.1 406: HTTP/1.1 406 Not Acceptable
1.1 418: HTTP/1.1 418 Unknown Status Code
1.1 426: HTTP/1.1 426 Upgrade Required
1.1 451: HTTP/1.1 451 Unavailable For Legal Reasons
1.1 507: HTTP/1.1 507 Unknown Status Code
1.1 511: HTTP/1.1 511 Network Authentication Required
1.1 299: HTTP/1.1 299 Unknown Status Code
1.1 103: HTTP/1.1 103 Unknown Status Code
1.0 a: HTTP/1.0 403 Access Denied
1.0 404: HTTP/1.0 404 Not Found
1.0 299: HTTP/1.0 299 Unknown Status Code
