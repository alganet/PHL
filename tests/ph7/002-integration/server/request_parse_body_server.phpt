--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: request_parse_body() parses the request's body
--DESCRIPTION--
Under the server, request_parse_body() reads the request's Content-Type (none
throws; one that is neither urlencoded nor multipart is "not supported") and
parses a urlencoded body as php's POST handler does: `&` alone separates,
the field past max_input_vars is kept as the warning stops, and a body over
post_max_size warns and is not read. The SAPI reads a body from the client
once -- a POST's at request startup, else the first php://input or parse --
so a later read finds it empty, and php://input then reads that.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvrpb_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/v.php", <<<'PHP'
<?php
$o = json_decode($_GET['o'] ?? '[]', true);
if (isset($_GET['first'])) { echo 'input first: ', json_encode(file_get_contents('php://input')), "\n"; }
try { echo json_encode(request_parse_body($o)), "\n"; } catch (Throwable $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
echo 'input: ', json_encode(file_get_contents('php://input')), ' post: ', json_encode($_POST), "\n";
PHP);
$port = phpt_free_port(22050, 50);
$fp = popen('"' . $phl . '" -n -d display_errors=1 -d html_errors=0 -d log_errors=0 -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 50; $t++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($probe !== false) { fclose($probe); break; }
    usleep(100000);
}
$u = 'application/x-www-form-urlencoded';
$requests = [
    ['PUT', '', $u, 'a=1&b[]=2'],
    ['PUT', '', "Application/X-WWW-Form-Urlencoded; charset=x", 'c+d=%41+&&=2&e'],
    ['PUT', 'first=1', $u, 'c=3'],
    ['POST', '', $u, 'c=3'],
    ['POST', 'first=1', 'text/plain', 'c=3'],
    ['POST', '', null, 'c=3'],
    ['PATCH', '', 'text/plain', 'c=3'],
    ['PUT', '', '', 'c=3'],
    ['DELETE', '', $u, ''],
    ['PUT', 'o=' . urlencode('{"max_input_vars":1}'), $u, 'a=1&b=2&c=3'],
    ['PUT', 'o=' . urlencode('{"max_input_vars":2}'), $u, 'a;b=1&'],
    ['PUT', 'o=' . urlencode('{"post_max_size":"7"}'), $u, 'a=1&b=2'],
    ['PUT', 'o=' . urlencode('{"post_max_size":6}'), $u, 'a=1&b=2'],
];
foreach ($requests as [$method, $query, $type, $body]) {
    $req = "$method /v.php" . ($query === '' ? '' : "?$query") . " HTTP/1.1\r\nHost: localhost\r\n";
    if ($type !== null) {
        $req .= "Content-Type: $type\r\n";
    }
    if ($body !== '') {
        $req .= 'Content-Length: ' . strlen($body) . "\r\n";
    }
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, $req . "\r\n" . $body);
    $out = stream_get_contents($s);
    fclose($s);
    $out = substr($out, strpos($out, "\r\n\r\n") + 4);
    echo "$method ", $type ?? '(no type)', " $query: ", str_replace($tmpdir, '%DIR%', trim($out)), "\n";
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/v.php");
rmdir($tmpdir);
?>
--EXPECT--
PUT application/x-www-form-urlencoded : [{"a":"1","b":["2"]},[]]
input: "a=1&b[]=2" post: []
PUT Application/X-WWW-Form-Urlencoded; charset=x : [{"c_d":"A ","e":""},[]]
input: "c+d=%41+&&=2&e" post: []
PUT application/x-www-form-urlencoded first=1: input first: "c=3"
[[],[]]
input: "" post: []
POST application/x-www-form-urlencoded : [[],[]]
input: "" post: {"c":"3"}
POST text/plain first=1: input first: "c=3"
RequestParseBodyException: Content-Type "text/plain" is not supported
input: "" post: []
POST (no type) : RequestParseBodyException: Request does not provide a content type
input: "c=3" post: []
PATCH text/plain : RequestParseBodyException: Content-Type "text/plain" is not supported
input: "c=3" post: []
PUT  : RequestParseBodyException: Content-Type "" is not supported
input: "c=3" post: []
DELETE application/x-www-form-urlencoded : [[],[]]
input: "" post: []
PUT application/x-www-form-urlencoded o=%7B%22max_input_vars%22%3A1%7D: Warning: request_parse_body(): Input variables exceeded 1. To increase the limit change max_input_vars in php.ini. in %DIR%/v.php on line 4
[{"a":"1","b":"2"},[]]
input: "a=1&b=2&c=3" post: []
PUT application/x-www-form-urlencoded o=%7B%22max_input_vars%22%3A2%7D: [{"a;b":"1"},[]]
input: "a;b=1&" post: []
PUT application/x-www-form-urlencoded o=%7B%22post_max_size%22%3A%227%22%7D: [{"a":"1","b":"2"},[]]
input: "a=1&b=2" post: []
PUT application/x-www-form-urlencoded o=%7B%22post_max_size%22%3A6%7D: Warning: request_parse_body(): POST Content-Length of 7 bytes exceeds the limit of 6 bytes in %DIR%/v.php on line 4
[[],[]]
input: "a=1&b=2" post: []