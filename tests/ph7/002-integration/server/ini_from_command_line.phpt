--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Built-in server: -c and -d reach every request
--DESCRIPTION--
php -S applies the command line's php.ini directives to each request it
serves: the -c file first, then every -d over it. The server used to build
its engine without them, so a served script read the defaults. A directive
a request changes is back at the command line's value for the next one.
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
$tmpdir = sys_get_temp_dir() . '/phl_srvcli_' . getmypid();
require __DIR__ . '/free_port.inc';
$port = phpt_free_port(19800);
mkdir($tmpdir);
file_put_contents("$tmpdir/d.php", '<?php echo ini_get("user_agent"), "|", ini_get("default_charset"), "|",'
    . ' date_default_timezone_get(), "|", ini_get("arg_separator.output"), "\n"; ini_set("user_agent", "changed");');
file_put_contents("$tmpdir/my.ini", "user_agent=fromfile\narg_separator.output=\";\"\ndefault_charset=ascii\n");

$fp = popen('"' . $phl . '" -c "' . $tmpdir . '/my.ini" -d default_charset=latin1 -d date.timezone=America/Sao_Paulo'
    . ' -S localhost:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);

for ($i = 1; $i <= 2; $i++) {
    $s = fsockopen('localhost', $port, $errno, $errstr, 5);
    fwrite($s, "GET /d.php HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    $out = stream_get_contents($s);
    fclose($s);
    echo explode("\r\n\r\n", $out, 2)[1] ?? '';
}

popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
unlink("$tmpdir/d.php");
unlink("$tmpdir/my.ini");
rmdir($tmpdir);
?>
--EXPECT--
fromfile|latin1|America/Sao_Paulo|;
fromfile|latin1|America/Sao_Paulo|;
