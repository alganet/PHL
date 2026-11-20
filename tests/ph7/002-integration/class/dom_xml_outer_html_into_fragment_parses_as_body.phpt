--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
outerHTML over a fragment child of an XML document parses for an XHTML body context
--FILE--
<?php
$dom = Dom\XMLDocument::createFromString('<root xmlns="urn:a"/>');
foreach (['<a/><b>t</b>', 'just text', '', '<x:y xmlns:x="urn:x"/>', '<p xmlns="urn:q">q</p>', '<unclosed>', '<a><b/></a>tail', '<svg xmlns="http://www.w3.org/2000/svg"/>'] as $html) {
  $f = $dom->createDocumentFragment();
  $f->appendChild($dom->createElement('old'));
  $f->appendChild($dom->createComment('keep'));
  try { $f->firstChild->outerHTML = $html; echo var_export($html, true), " => ", $dom->saveXML($f), "\n"; }
  catch (Throwable $e) { echo var_export($html, true), " ", get_class($e), ": ", $e->getMessage(), " => ", $dom->saveXML($f), "\n"; }
  if ($f->firstChild instanceof Dom\Element) echo "  ns: ", var_export($f->firstChild->namespaceURI, true), "\n";
}
--EXPECT--
'<a/><b>t</b>' => <a xmlns="http://www.w3.org/1999/xhtml"></a><b xmlns="http://www.w3.org/1999/xhtml">t</b><!--keep-->
  ns: 'http://www.w3.org/1999/xhtml'
'just text' => just text<!--keep-->
'' => <!--keep-->
'<x:y xmlns:x="urn:x"/>' => <x:y xmlns:x="urn:x"/><!--keep-->
  ns: 'urn:x'
'<p xmlns="urn:q">q</p>' => <p xmlns="urn:q">q</p><!--keep-->
  ns: 'urn:q'
'<unclosed>' DOMException: XML fragment is not well-formed => <old/><!--keep-->
  ns: NULL
'<a><b/></a>tail' => <a xmlns="http://www.w3.org/1999/xhtml"><b></b></a>tail<!--keep-->
  ns: 'http://www.w3.org/1999/xhtml'
'<svg xmlns="http://www.w3.org/2000/svg"/>' => <svg xmlns="http://www.w3.org/2000/svg"/><!--keep-->
  ns: 'http://www.w3.org/2000/svg'
