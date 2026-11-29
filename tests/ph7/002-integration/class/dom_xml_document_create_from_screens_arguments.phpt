--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\XMLDocument::createFromString() and createFromFile() refuse bad options and encodings in php's order
--FILE--
<?php
$x = '<?xml version="1.0"?><c/>';
function t($f) { try { $f(); echo "ok\n"; } catch (Throwable $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
echo "-- options\n";
foreach ([-1, 1 << 30, 1 << 25, LIBXML_NOXMLDECL, LIBXML_HTML_NOIMPLIED, LIBXML_RECOVER | LIBXML_NOCDATA, LIBXML_NOBLANKS, LIBXML_BIGLINES] as $o) {
  echo "$o: "; t(fn() => Dom\XMLDocument::createFromString($x, $o));
}
echo "-- override encoding\n";
// (not '': libxml 2.13+ answers its encoding lookup for the empty name and
// 2.9 does not, so php accepts or refuses it per its build)
foreach (['UTF-8', 'latin1', 'ascii', 'nope', "UTF-8\0x", null] as $e) {
  echo var_export($e, true), ": "; t(fn() => Dom\XMLDocument::createFromString($x, 0, $e));
}
echo "-- order\n";
t(fn() => Dom\XMLDocument::createFromString($x, -1, 'nope'));
t(fn() => Dom\XMLDocument::createFromString($x, -1, "a\0"));
t(fn() => Dom\XMLDocument::createFromString('', -1, 'nope'));
t(fn() => Dom\XMLDocument::createFromString('', 0, "a\0"));
t(fn() => Dom\XMLDocument::createFromFile('', -1));
t(fn() => Dom\XMLDocument::createFromFile("x\0y", -1));
t(fn() => Dom\XMLDocument::createFromFile("x\0y", 0, 'nope'));
t(fn() => Dom\XMLDocument::createFromFile("x\0y"));
t(fn() => Dom\XMLDocument::createFromFile("a%00b", -1));
t(fn() => Dom\XMLDocument::createFromFile(__FILE__ . '.missing', -1));
t(fn() => Dom\XMLDocument::createFromFile(__FILE__ . '.missing', 0, 'nope'));
--EXPECTF--
-- options
-1: ValueError: Dom\XMLDocument::createFromString(): Argument #2 ($options) contains invalid flags (allowed flags: LIBXML_RECOVER, LIBXML_NOENT, %ALIBXML_DTDLOAD, LIBXML_DTDATTR, LIBXML_DTDVALID, LIBXML_NOERROR, LIBXML_NOWARNING, LIBXML_NOBLANKS, LIBXML_XINCLUDE, LIBXML_NSCLEAN, LIBXML_NOCDATA, LIBXML_NONET, LIBXML_PEDANTIC, LIBXML_COMPACT, LIBXML_PARSEHUGE, LIBXML_BIGLINES)
1073741824: ValueError: Dom\XMLDocument::createFromString(): Argument #2 ($options) contains invalid flags (allowed flags: LIBXML_RECOVER, LIBXML_NOENT, %ALIBXML_DTDLOAD, LIBXML_DTDATTR, LIBXML_DTDVALID, LIBXML_NOERROR, LIBXML_NOWARNING, LIBXML_NOBLANKS, LIBXML_XINCLUDE, LIBXML_NSCLEAN, LIBXML_NOCDATA, LIBXML_NONET, LIBXML_PEDANTIC, LIBXML_COMPACT, LIBXML_PARSEHUGE, LIBXML_BIGLINES)
33554432: ValueError: Dom\XMLDocument::createFromString(): Argument #2 ($options) contains invalid flags (allowed flags: LIBXML_RECOVER, LIBXML_NOENT, %ALIBXML_DTDLOAD, LIBXML_DTDATTR, LIBXML_DTDVALID, LIBXML_NOERROR, LIBXML_NOWARNING, LIBXML_NOBLANKS, LIBXML_XINCLUDE, LIBXML_NSCLEAN, LIBXML_NOCDATA, LIBXML_NONET, LIBXML_PEDANTIC, LIBXML_COMPACT, LIBXML_PARSEHUGE, LIBXML_BIGLINES)
2: ok
8192: ok
16385: ok
256: ok
4194304: ok
-- override encoding
'UTF-8': ok
'latin1': ok
'ascii': ok
'nope': ValueError: Dom\XMLDocument::createFromString(): Argument #3 ($overrideEncoding) must be a valid document encoding
'UTF-8' . "\0" . 'x': ValueError: Dom\XMLDocument::createFromString(): Argument #3 ($overrideEncoding) must not contain any null bytes
NULL: ok
-- order
ValueError: Dom\XMLDocument::createFromString(): Argument #2 ($options) contains invalid flags (allowed flags: LIBXML_RECOVER, LIBXML_NOENT, %ALIBXML_DTDLOAD, LIBXML_DTDATTR, LIBXML_DTDVALID, LIBXML_NOERROR, LIBXML_NOWARNING, LIBXML_NOBLANKS, LIBXML_XINCLUDE, LIBXML_NSCLEAN, LIBXML_NOCDATA, LIBXML_NONET, LIBXML_PEDANTIC, LIBXML_COMPACT, LIBXML_PARSEHUGE, LIBXML_BIGLINES)
ValueError: Dom\XMLDocument::createFromString(): Argument #3 ($overrideEncoding) must not contain any null bytes
ValueError: Dom\XMLDocument::createFromString(): Argument #1 ($source) must not be empty
ValueError: Dom\XMLDocument::createFromString(): Argument #3 ($overrideEncoding) must not contain any null bytes
ValueError: Dom\XMLDocument::createFromFile(): Argument #1 ($path) must not be empty
ValueError: Dom\XMLDocument::createFromFile(): Argument #2 ($options) contains invalid flags (allowed flags: LIBXML_RECOVER, LIBXML_NOENT, %ALIBXML_DTDLOAD, LIBXML_DTDATTR, LIBXML_DTDVALID, LIBXML_NOERROR, LIBXML_NOWARNING, LIBXML_NOBLANKS, LIBXML_XINCLUDE, LIBXML_NSCLEAN, LIBXML_NOCDATA, LIBXML_NONET, LIBXML_PEDANTIC, LIBXML_COMPACT, LIBXML_PARSEHUGE, LIBXML_BIGLINES)
ValueError: Dom\XMLDocument::createFromFile(): Argument #3 ($overrideEncoding) must be a valid document encoding
ValueError: Dom\XMLDocument::createFromFile(): Argument #1 ($path) must not contain any null bytes
ValueError: Dom\XMLDocument::createFromFile(): Argument #1 ($path) must not contain percent-encoded NUL bytes
ValueError: Dom\XMLDocument::createFromFile(): Argument #2 ($options) contains invalid flags (allowed flags: LIBXML_RECOVER, LIBXML_NOENT, %ALIBXML_DTDLOAD, LIBXML_DTDATTR, LIBXML_DTDVALID, LIBXML_NOERROR, LIBXML_NOWARNING, LIBXML_NOBLANKS, LIBXML_XINCLUDE, LIBXML_NSCLEAN, LIBXML_NOCDATA, LIBXML_NONET, LIBXML_PEDANTIC, LIBXML_COMPACT, LIBXML_PARSEHUGE, LIBXML_BIGLINES)
ValueError: Dom\XMLDocument::createFromFile(): Argument #3 ($overrideEncoding) must be a valid document encoding
