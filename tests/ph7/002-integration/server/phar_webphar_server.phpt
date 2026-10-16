--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Phar::webPhar() answers a request under the built-in server
--DESCRIPTION--
The front controller an archive's stub calls. The entry is whatever of the
request follows the archive's name: an empty one is a 301 to the index (the
default /index.php, or the one named), trailing segments past a real entry
are its PATH_INFO, a missing entry runs the archive's not-found script or
prints php's 404 page, and a rewrite callback may replace the entry or refuse
it (true or false is the 403 page; anything else throws). A .php or .inc
entry runs; anything else is sent with Content-length and its mime type, from
the caller's table first (a string, or Phar::PHP to run it) and then php's own
table, where a query string stays part of the extension. $_SERVER is
rewritten to name the entry, the old values kept under PHAR_ names, only when
the stub itself names $_SERVER: php builds that array when compiled code
first mentions it, and webPhar() leaves alone one that does not exist yet.
Compared by status, Location, mime type and body.
--SKIPIF--
<?php
$fp = popen("curl --version 2>/dev/null", "r");
$out = fgets($fp);
fclose($fp);
if (strlen($out) == 0) { echo "skip curl not available"; }
?>
--INI--
phar.readonly=0
--FILE--
<?php
$phl = getenv('PHPT_TARGET_EXECUTABLE');
$tmpdir = sys_get_temp_dir() . '/phl_webphar_' . getmypid();
require __DIR__ . '/free_port.inc';
$port = phpt_free_port(19400);
mkdir($tmpdir);
$show = '<?php echo basename(__FILE__), " SN=", $_SERVER["SCRIPT_NAME"], " RU=", $_SERVER["REQUEST_URI"],'
    . ' " PS=", $_SERVER["PHP_SELF"], " PI=", $_SERVER["PATH_INFO"] ?? "-", " ",'
    . ' json_encode(array_filter($_SERVER, fn($k) => str_starts_with($k, "PHAR_") && $k !== "PHAR_SCRIPT_FILENAME", ARRAY_FILTER_USE_KEY)),'
    . ' " SF=", isset($_SERVER["PHAR_SCRIPT_FILENAME"]) ? substr($_SERVER["SCRIPT_FILENAME"], 0, 7) : "-", "\n";';
$stubs = [
    'a' => '$x = $_SERVER; Phar::mungServer(["REQUEST_URI", "PHP_SELF", "SCRIPT_NAME", "SCRIPT_FILENAME"]);'
         . ' Phar::webPhar(null, null, null, ["weird" => Phar::PHP, "css" => "text/x-mine"]);',
    'b' => 'Phar::mungServer(["REQUEST_URI", "SCRIPT_NAME"]); Phar::webPhar(null, null, "404.php");',
    'c' => 'try { Phar::webPhar(null, "sub/a.php", null, [], function ($e) { return match ($e) {'
         . ' "/null" => null, "/true" => true, "/false" => false, "/noslash" => "s.txt", "/re" => "/sub/a.php/z", default => $e }; });'
         . ' } catch (PharException $e) { echo $e->getMessage(), "\n"; }',
    'd' => 'Phar::webPhar(null, "missing.php");',
    'e' => 'try { Phar::webPhar(null, null, null, ["css" => 7, "txt" => [1]]); } catch (PharException $e) { echo $e->getMessage(), "\n"; }',
];
foreach ($stubs as $name => $stub) {
    $p = new Phar("$tmpdir/$name.phar.php");
    $p['index.php'] = $show;
    $p['sub/a.php'] = $show;
    $p['s.txt'] = "plain text\n";
    $p['noext'] = "noext\n";
    $p['x.css'] = "body{}\n";
    $p['x.weird'] = '<?php echo "weird ran\n";';
    $p['x.inc'] = $show;
    $p['404.php'] = '<?php echo "MY404 ", basename(__FILE__), "\n";';
    $p['x.phps'] = "#!/usr/bin/env php\n<?php\n// shown, not run\necho \"<b>\" . 1;\n";
    $p->setStub("<?php $stub echo \"AFTER\\n\"; __HALT_COMPILER();");
    unset($p);
}

$fp = popen('"' . $phl . '" -S localhost:' . $port . ' -t "' . $tmpdir . '" >/dev/null 2>&1 & echo $!', 'r');
$pid = trim(fgets($fp));
fclose($fp);
usleep(500000);

foreach (['/a.phar.php/index.php', '/a.phar.php/sub/a.php/extra/x', '/a.phar.php/x.inc', '/a.phar.php/x.weird',
          '/a.phar.php/x.css', '/a.phar.php/s.txt', '/a.phar.php/s.txt?q=1', '/a.phar.php/sub/a.php?q=1',
          '/a.phar.php/noext', '/a.phar.php/s.txt/more', '/a.phar.php/nope', '/a.phar.php/.phar/stub.php',
          '/a.phar.php', '/a.phar.php/', '/b.phar.php/index.php', '/b.phar.php/sub/a.php/e', '/b.phar.php/nope',
          '/c.phar.php', '/c.phar.php/null', '/c.phar.php/true', '/c.phar.php/false', '/c.phar.php/noslash',
          '/c.phar.php/re', '/d.phar.php/', '/e.phar.php/x.css', '/e.phar.php/s.txt', '/a.phar.php/x.phps'] as $u) {
    $fp2 = popen('curl -s -i --max-time 10 "http://localhost:' . $port . $u . '" 2>/dev/null', 'r');
    $out = '';
    while (!feof($fp2)) { $out .= fgets($fp2); }
    fclose($fp2);
    [$head, $body] = explode("\r\n\r\n", $out, 2) + [1 => ''];
    $lines = explode("\r\n", $head);
    $status = explode(' ', $lines[0])[1] ?? '?';
    $extra = '';
    foreach ($lines as $l) {
        if (stripos($l, 'Location:') === 0) $extra .= ' ' . trim($l);
        if (stripos($l, 'Content-type:') === 0) $extra .= ' [' . strtolower(trim(explode(';', substr($l, 13))[0])) . ']';
    }
    echo "$u: $status$extra\n", $body === '' ? '' : rtrim($body) . "\n";
}

popen('kill ' . $pid . ' 2>/dev/null', 'r');
usleep(200000);
foreach (array_keys($stubs) as $name) unlink("$tmpdir/$name.phar.php");
rmdir($tmpdir);
?>
--EXPECT--
/a.phar.php/index.php: 200 [text/html]
index.php SN=/index.php RU=/index.php PS=/index.php PI=/index.php {"PHAR_REQUEST_URI":"\/a.phar.php\/index.php","PHAR_PHP_SELF":"\/a.phar.php\/index.php","PHAR_SCRIPT_NAME":"\/a.phar.php"} SF=phar://
/a.phar.php/sub/a.php/extra/x: 200 [text/html]
a.php SN=/sub/a.php RU=/sub/a.php/extra/x PS=/sub/a.php/extra/x PI=/extra/x {"PHAR_PATH_INFO":"\/sub\/a.php\/extra\/x","PHAR_REQUEST_URI":"\/a.phar.php\/sub\/a.php\/extra\/x","PHAR_PHP_SELF":"\/a.phar.php\/sub\/a.php\/extra\/x","PHAR_SCRIPT_NAME":"\/a.phar.php"} SF=phar://
/a.phar.php/x.inc: 200 [text/html]
x.inc SN=/x.inc RU=/x.inc PS=/x.inc PI=/x.inc {"PHAR_REQUEST_URI":"\/a.phar.php\/x.inc","PHAR_PHP_SELF":"\/a.phar.php\/x.inc","PHAR_SCRIPT_NAME":"\/a.phar.php"} SF=phar://
/a.phar.php/x.weird: 200 [text/html]
weird ran
/a.phar.php/x.css: 200 [text/x-mine]
body{}
/a.phar.php/s.txt: 200 [text/plain]
plain text
/a.phar.php/s.txt?q=1: 200 [application/octet-stream]
plain text
/a.phar.php/sub/a.php?q=1: 200 [application/octet-stream]
<?php echo basename(__FILE__), " SN=", $_SERVER["SCRIPT_NAME"], " RU=", $_SERVER["REQUEST_URI"], " PS=", $_SERVER["PHP_SELF"], " PI=", $_SERVER["PATH_INFO"] ?? "-", " ", json_encode(array_filter($_SERVER, fn($k) => str_starts_with($k, "PHAR_") && $k !== "PHAR_SCRIPT_FILENAME", ARRAY_FILTER_USE_KEY)), " SF=", isset($_SERVER["PHAR_SCRIPT_FILENAME"]) ? substr($_SERVER["SCRIPT_FILENAME"], 0, 7) : "-", "\n";
/a.phar.php/noext: 200 [text/plain]
noext
/a.phar.php/s.txt/more: 200 [text/plain]
plain text
/a.phar.php/nope: 404 [text/html]
<html>
 <head>
  <title>File Not Found</title>
 </head>
 <body>
  <h1>404 - File Not Found</h1>
 </body>
</html>
/a.phar.php/.phar/stub.php: 404 [text/html]
<html>
 <head>
  <title>File Not Found</title>
 </head>
 <body>
  <h1>404 - File Not Found</h1>
 </body>
</html>
/a.phar.php: 301 Location: /a.phar.php/index.php [text/html]
/a.phar.php/: 301 Location: /a.phar.php/index.php [text/html]
/b.phar.php/index.php: 200 [text/html]
index.php SN=/b.phar.php RU=/b.phar.php/index.php PS=/b.phar.php/index.php PI=/index.php [] SF=-
/b.phar.php/sub/a.php/e: 200 [text/html]
a.php SN=/b.phar.php RU=/b.phar.php/sub/a.php/e PS=/b.phar.php/sub/a.php/e PI=/sub/a.php/e [] SF=-
/b.phar.php/nope: 200 [text/html]
MY404 404.php
/c.phar.php: 301 Location: /c.phar.php/sub/a.php [text/html]
/c.phar.php/null: 200 [text/html]
phar error: rewrite callback must return a string or false
AFTER
/c.phar.php/true: 403 [text/html]
<html>
 <head>
  <title>Access Denied</title>
 </head>
 <body>
  <h1>403 - File Access Denied</h1>
 </body>
</html>
/c.phar.php/false: 403 [text/html]
<html>
 <head>
  <title>Access Denied</title>
 </head>
 <body>
  <h1>403 - File Access Denied</h1>
 </body>
</html>
/c.phar.php/noslash: 200 [text/plain]
plain text
/c.phar.php/re: 200 [text/html]
a.php SN=/c.phar.php RU=/c.phar.php/re PS=/c.phar.php/re PI=/re [] SF=-
/d.phar.php/: 404 [text/html]
<html>
 <head>
  <title>File Not Found</title>
 </head>
 <body>
  <h1>404 - File Not Found</h1>
 </body>
</html>
/e.phar.php/x.css: 200 [text/html]
Unknown mime type specifier used, only Phar::PHP, Phar::PHPS and a mime type string are allowed
AFTER
/e.phar.php/s.txt: 200 [text/html]
Unknown mime type specifier used (not a string or int), only Phar::PHP, Phar::PHPS and a mime type string are allowed
AFTER
/a.phar.php/x.phps: 200 [text/html]
<pre><code style="color: #000000">#!/usr/bin/env php
<span style="color: #0000BB">&lt;?php
</span><span style="color: #FF8000">// shown, not run
</span><span style="color: #007700">echo </span><span style="color: #DD0000">"&lt;b&gt;" </span><span style="color: #007700">. </span><span style="color: #0000BB">1</span><span style="color: #007700">;
</span></code></pre>
