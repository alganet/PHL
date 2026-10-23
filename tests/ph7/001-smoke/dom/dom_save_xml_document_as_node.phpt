--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
saveXML($doc) with the document itself as the node is php's node dump: the declaration always names an encoding, the bytes stay UTF-8, and LIBXML_NOXMLDECL is ignored where saveXML() honours it
--EXTENSIONS--
dom
--FILE--
<?php
$show = function ($s) { if (!preg_match("//u", $s)) { $s = "hex " . bin2hex($s); } echo strlen($s), ' ', str_replace("\n", "|", $s), "\n"; };
foreach ([
    '<a><b/></a>',
    '<?xml version="1.0"?><a><b/></a>',
    '<?xml version="1.0" encoding="ISO-8859-1"?><a>' . "\xE9" . '</a>',
    '<?xml version="1.0" standalone="yes"?><!DOCTYPE a><a/>',
] as $x) {
    $d = new DOMDocument;
    $d->loadXML($x);
    echo "-- ", bin2hex($x), "\n";
    $show($d->saveXML($d));
    $show($d->saveXML($d, LIBXML_NOXMLDECL));
    $show($d->saveXML($d, LIBXML_NOEMPTYTAG));
    $show($d->saveXML(null, LIBXML_NOXMLDECL));
    $d->formatOutput = true;
    $show($d->saveXML($d));
    $show($d->saveXML($d->documentElement, LIBXML_NOEMPTYTAG));
}
echo "-- new documents\n";
$show((new DOMDocument)->saveXML());
$d = new DOMDocument;
$show($d->saveXML($d));
$d = new DOMDocument('1.0', 'utf-16');
$d->appendChild($d->createElement('z'));
$show($d->saveXML($d));
$d = new DOMDocument;
$d->loadXML('<a/>');
$d->xmlStandalone = true;
$d->encoding = 'iso-8859-1';
$d->documentElement->appendChild($d->createTextNode("\u{E9}"));
$show(bin2hex($d->saveXML($d)));
echo "-- HTML documents\n";
$h = new DOMDocument;
@$h->loadHTML('<p>x<br></p>');
$show($h->saveXML($h));
$show($h->saveXML($h, LIBXML_NOEMPTYTAG));
echo "-- php 8.4's tree\n";
foreach (['<a><b/></a>', '<?xml version="1.0" encoding="ISO-8859-1"?><a>' . "\xE9" . '</a>'] as $x) {
    $m = Dom\XMLDocument::createFromString($x);
    $show(bin2hex($m->saveXml($m)));
    $show(bin2hex($m->saveXml($m, LIBXML_NOXMLDECL)));
    $show(bin2hex($m->saveXml(null, LIBXML_NOXMLDECL)));
}
--EXPECT--
-- 3c613e3c622f3e3c2f613e
51 <?xml version="1.0" encoding="UTF-8"?>|<a><b/></a>|
51 <?xml version="1.0" encoding="UTF-8"?>|<a><b/></a>|
54 <?xml version="1.0" encoding="UTF-8"?>|<a><b></b></a>|
12 <a><b/></a>|
55 <?xml version="1.0" encoding="UTF-8"?>|<a>|  <b/>|</a>|
18 <a>|  <b></b>|</a>
-- 3c3f786d6c2076657273696f6e3d22312e30223f3e3c613e3c622f3e3c2f613e
51 <?xml version="1.0" encoding="UTF-8"?>|<a><b/></a>|
51 <?xml version="1.0" encoding="UTF-8"?>|<a><b/></a>|
54 <?xml version="1.0" encoding="UTF-8"?>|<a><b></b></a>|
12 <a><b/></a>|
55 <?xml version="1.0" encoding="UTF-8"?>|<a>|  <b/>|</a>|
18 <a>|  <b></b>|</a>
-- 3c3f786d6c2076657273696f6e3d22312e302220656e636f64696e673d2249534f2d383835392d31223f3e3c613ee93c2f613e
54 <?xml version="1.0" encoding="ISO-8859-1"?>|<a>é</a>|
54 <?xml version="1.0" encoding="ISO-8859-1"?>|<a>é</a>|
54 <?xml version="1.0" encoding="ISO-8859-1"?>|<a>é</a>|
22 hex 3c613ee93c2f613e0a
54 <?xml version="1.0" encoding="ISO-8859-1"?>|<a>é</a>|
9 <a>é</a>
-- 3c3f786d6c2076657273696f6e3d22312e3022207374616e64616c6f6e653d22796573223f3e3c21444f435459504520613e3c612f3e
74 <?xml version="1.0" encoding="UTF-8" standalone="yes"?>|<!DOCTYPE a>|<a/>|
74 <?xml version="1.0" encoding="UTF-8" standalone="yes"?>|<!DOCTYPE a>|<a/>|
77 <?xml version="1.0" encoding="UTF-8" standalone="yes"?>|<!DOCTYPE a>|<a></a>|
18 <!DOCTYPE a>|<a/>|
74 <?xml version="1.0" encoding="UTF-8" standalone="yes"?>|<!DOCTYPE a>|<a/>|
7 <a></a>
-- new documents
22 <?xml version="1.0"?>|
39 <?xml version="1.0" encoding="UTF-8"?>|
45 <?xml version="1.0" encoding="utf-16"?>|<z/>|
142 3c3f786d6c2076657273696f6e3d22312e302220656e636f64696e673d2269736f2d383835392d3122207374616e64616c6f6e653d22796573223f3e0a3c613ec3a93c2f613e0a
-- HTML documents
203 <?xml version="1.0" encoding="UTF-8" standalone="yes"?>|<!DOCTYPE html PUBLIC "-//W3C//DTD HTML 4.0 Transitional//EN" "http://www.w3.org/TR/REC-html40/loose.dtd">|<html><body><p>x<br/></p></body></html>|
207 <?xml version="1.0" encoding="UTF-8" standalone="yes"?>|<!DOCTYPE html PUBLIC "-//W3C//DTD HTML 4.0 Transitional//EN" "http://www.w3.org/TR/REC-html40/loose.dtd">|<html><body><p>x<br></br></p></body></html>|
-- php 8.4's tree
100 3c3f786d6c2076657273696f6e3d22312e302220656e636f64696e673d225554462d38223f3e0a3c613e3c622f3e3c2f613e
100 3c3f786d6c2076657273696f6e3d22312e302220656e636f64696e673d225554462d38223f3e0a3c613e3c622f3e3c2f613e
22 3c613e3c622f3e3c2f613e
104 3c3f786d6c2076657273696f6e3d22312e302220656e636f64696e673d2249534f2d383835392d31223f3e0a3c613ee93c2f613e
104 3c3f786d6c2076657273696f6e3d22312e302220656e636f64696e673d2249534f2d383835392d31223f3e0a3c613ee93c2f613e
16 3c613ee93c2f613e
