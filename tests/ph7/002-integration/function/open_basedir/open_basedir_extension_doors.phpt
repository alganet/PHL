--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
open_basedir reaches the extensions' file doors: zlib, a libxml load reads a refused name as missing while a save warns, xmlwriter, finfo, SQLite3 (ATTACH too) and PDO refuse with php's exception, and Phar::loadPhar
--FILE--
<?php
$D = __DIR__ . '/open_basedir_ext.d';
@mkdir($D); @mkdir("$D/in"); @mkdir("$D/out");
file_put_contents("$D/out/f.xml", "<a/>");
file_put_contents("$D/in/g.xml", "<b/>");
$N = str_replace('\\', '/', $D);
$norm = fn($s) => str_replace($N, 'D', str_replace('\\', '/', (string)$s));
// libxml 2.13 reworded its loader's warning ("failed to load external entity
// \"X\"" became "failed to load \"X\": <reason>"); php prints its own build's
// libxml before 2.13 also prints "xmlNewTextWriterFilename : cannot open uri" for
// the refused xmlwriter_open_uri; 2.13+ raises it on no channel and it is never
// seen. php prints its own build's answer, so that one line is set aside.
set_error_handler(function ($n, $s) use ($norm) { if (str_contains($s, 'xmlNewTextWriterFilename : cannot open uri')) { return true; } echo "  W: ", preg_replace('/failed to load (?:external entity )?("[^"]*")(?:: No such file or directory)?/', 'failed to load $1', $norm($s)), "\n"; return true; });
ini_set('open_basedir', "$D/in");
$o = "$D/out/f.xml";
$calls = [
    'gzopen' => fn() => gzopen($o, 'r'),
    'compress.zlib://' => fn() => file_get_contents("compress.zlib://$o"),
    'DOMDocument::load' => fn() => (new DOMDocument)->load($o),
    'DOMDocument::save' => fn() => (function () use ($D) { $d = new DOMDocument; $d->loadXML('<a/>'); return $d->save("$D/out/s.xml"); })(),
    'simplexml_load_file' => fn() => simplexml_load_file($o),
    'SimpleXMLElement::asXML' => fn() => simplexml_load_string('<a/>')->asXML("$D/out/x.xml"),
    'xmlwriter_open_uri' => fn() => xmlwriter_open_uri("$D/out/w.xml"),
    'inside: simplexml_load_file' => fn() => simplexml_load_file("$D/in/g.xml")->getName(),
    'finfo_open' => fn() => finfo_open(FILEINFO_NONE, "$D/out/magic"),
    'finfo_file' => fn() => finfo_file(finfo_open(), $o),
    'SQLite3' => fn() => new SQLite3("$D/out/db"),
    'SQLite3 ATTACH' => fn() => (function () use ($D) { $db = new SQLite3("$D/in/a.db"); $r = $db->exec("ATTACH DATABASE '$D/out/b.db' AS b"); $db->close(); return $r; })(),
    'PDO sqlite' => fn() => new PDO("sqlite:$D/out/db"),
    'Phar::loadPhar' => fn() => Phar::loadPhar("$D/out/p.phar"),
];
foreach ($calls as $name => $f) {
    echo "$name:\n";
    try {
        $r = $f();
        echo "  = ", is_object($r) ? get_class($r) : (is_resource($r) ? 'resource' : var_export($r, true)), "\n";
    } catch (Throwable $e) {
        echo "  ", get_class($e), ": ", $norm($e->getMessage()), "\n";
    }
}
--CLEAN--
<?php
$D = __DIR__ . "/open_basedir_ext.d";
$w = function ($p) use (&$w) { if (is_dir($p) && !is_link($p)) { foreach (scandir($p) as $e) { if ($e !== "." && $e !== "..") { $w("$p/$e"); } } rmdir($p); } elseif (file_exists($p) || is_link($p)) { unlink($p); } };
$w($D);
--EXPECT--
gzopen:
  W: gzopen(): open_basedir restriction in effect. File(D/out/f.xml) is not within the allowed path(s): (D/in)
  W: gzopen(D/out/f.xml): Failed to open stream: Operation not permitted
  = false
compress.zlib://:
  W: file_get_contents(): open_basedir restriction in effect. File(D/out/f.xml) is not within the allowed path(s): (D/in)
  W: file_get_contents(compress.zlib://D/out/f.xml): Failed to open stream: operation failed
  = false
DOMDocument::load:
  W: DOMDocument::load(): I/O warning : failed to load "D/out/f.xml"
  = false
DOMDocument::save:
  W: DOMDocument::save(): open_basedir restriction in effect. File(D/out/s.xml) is not within the allowed path(s): (D/in)
  W: DOMDocument::save(D/out/s.xml): Failed to open stream: Operation not permitted
  = false
simplexml_load_file:
  W: simplexml_load_file(): I/O warning : failed to load "D/out/f.xml"
  = false
SimpleXMLElement::asXML:
  W: SimpleXMLElement::asXML(): open_basedir restriction in effect. File(D/out/x.xml) is not within the allowed path(s): (D/in)
  W: SimpleXMLElement::asXML(D/out/x.xml): Failed to open stream: Operation not permitted
  = false
xmlwriter_open_uri:
  W: xmlwriter_open_uri(): open_basedir restriction in effect. File(D/out/w.xml) is not within the allowed path(s): (D/in)
  W: xmlwriter_open_uri(D/out/w.xml): Failed to open stream: Operation not permitted
  = false
inside: simplexml_load_file:
  = 'b'
finfo_open:
  W: finfo_open(): open_basedir restriction in effect. File(D/out/magic) is not within the allowed path(s): (D/in)
  = false
finfo_file:
  W: finfo_file(): open_basedir restriction in effect. File(D/out/f.xml) is not within the allowed path(s): (D/in)
  W: finfo_file(D/out/f.xml): Failed to open stream: Operation not permitted
  = false
SQLite3:
  W: SQLite3::__construct(): open_basedir restriction in effect. File(D/out/db) is not within the allowed path(s): (D/in)
  Exception: open_basedir prohibits opening D/out/db
SQLite3 ATTACH:
  W: SQLite3::exec(): open_basedir restriction in effect. File(D/out/b.db) is not within the allowed path(s): (D/in)
  W: SQLite3::exec(): not authorized
  = false
PDO sqlite:
  PDOException: open_basedir prohibits opening D/out/db
Phar::loadPhar:
  W: Phar::loadPhar(): open_basedir restriction in effect. File(D/out/p.phar) is not within the allowed path(s): (D/in)
  = false
