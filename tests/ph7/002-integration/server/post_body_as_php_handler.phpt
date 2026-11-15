--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: $_POST is read the way php's POST handler reads the body
--DESCRIPTION--
php's POST handler takes the body as sent (no trimming), separates fields at
`&` alone -- arg_separator.input is the query string's -- registers a field
before counting it, so the one past max_input_vars is kept as its warning
stops the walk, and takes a urlencoded type with parameters after it
(jQuery's `; charset=UTF-8`) or in another case. A limit crossed while the
request arrays are built is "PHP Request Startup:" diagnostic, shown when
the script starts, on every request the server answers with the same script.
--SKIPIF--
<?php
if (PHP_OS == 'WINNT') { echo "skip the server is started and stopped through a POSIX shell"; }
?>
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_srvpost_' . getmypid();
require __DIR__ . '/free_port.inc';
mkdir($tmpdir);
file_put_contents("$tmpdir/p.php", "<?php echo json_encode([\$_GET, \$_POST, \$_COOKIE]), \"\\n\";\n");
$port = phpt_free_port(22100, 50);
$fp = popen('"' . $phl . '" -n -d "arg_separator.input=;&" -d max_input_vars=2 -d display_errors=1 -d html_errors=0 -d log_errors=0'
    . ' -S 127.0.0.1:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
for ($t = 0; $t < 100; $t++) {
    $probe = @fsockopen('127.0.0.1', $port, $errno, $errstr, 0.2);
    if ($probe !== false) { fclose($probe); break; }
    usleep(100000);
}
$u = 'application/x-www-form-urlencoded';
$requests = [
    ['POST', '', $u, 'a;b=1&c=2'],
    ['POST', '', $u, ' a=1 '],
    ['POST', '', $u, 'a=1&b=2&c=3'],
    ['POST', '', $u, 'x=%41+B&&=2&e'],
    ['POST', '', $u, 'a[=1&b%5B%5D=2'],
    ['POST', '', $u, 'a=1&b=2&c=3'],
    ['POST', '', 'Application/X-WWW-Form-Urlencoded; charset=UTF-8', 'q=1'],
    ['GET', '?a=1;b=2&c=3', null, ''],
    ['GET', '', null, '', 'a=1; b=2; c=3'],
    ['GET', '', null, ''],
];
foreach ($requests as $r) {
    [$method, $query, $type, $body] = $r;
    $req = "$method /p.php$query HTTP/1.1\r\nHost: localhost\r\n";
    if ($type !== null) {
        $req .= "Content-Type: $type\r\nContent-Length: " . strlen($body) . "\r\n";
    }
    if (isset($r[4])) {
        $req .= "Cookie: $r[4]\r\n";
    }
    $s = fsockopen('127.0.0.1', $port, $errno, $errstr, 5);
    fwrite($s, $req . "\r\n" . $body);
    $out = stream_get_contents($s);
    fclose($s);
    echo "$method$query ", json_encode($body), ': ', trim(substr($out, strpos($out, "\r\n\r\n") + 4)), "\n";
}
popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/p.php");
rmdir($tmpdir);
?>
--EXPECT--
POST "a;b=1&c=2": [[],{"a;b":"1","c":"2"},[]]
POST " a=1 ": [[],{"a":"1 "},[]]
POST "a=1&b=2&c=3": Warning: PHP Request Startup: Input variables exceeded 2. To increase the limit change max_input_vars in php.ini. in Unknown on line 0
[[],{"a":"1","b":"2","c":"3"},[]]
POST "x=%41+B&&=2&e": Warning: PHP Request Startup: Input variables exceeded 2. To increase the limit change max_input_vars in php.ini. in Unknown on line 0
[[],{"x":"A B"},[]]
POST "a[=1&b%5B%5D=2": [[],{"a_":"1","b":["2"]},[]]
POST "a=1&b=2&c=3": Warning: PHP Request Startup: Input variables exceeded 2. To increase the limit change max_input_vars in php.ini. in Unknown on line 0
[[],{"a":"1","b":"2","c":"3"},[]]
POST "q=1": [[],{"q":"1"},[]]
GET?a=1;b=2&c=3 "": Warning: PHP Request Startup: Input variables exceeded 2. To increase the limit change max_input_vars in php.ini. in Unknown on line 0
[{"a":"1","b":"2"},[],[]]
GET "": Warning: PHP Request Startup: Input variables exceeded 2. To increase the limit change max_input_vars in php.ini. in Unknown on line 0
[[],[],{"a":"1","b":"2"}]
GET "": [[],[],[]]