--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\Element::rename(): nothing moves into or out of the HTML namespace, and an HTML template keeps its name
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
$X = 'http://www.w3.org/1999/xhtml';
$h = Dom\HTMLDocument::createFromString('<!DOCTYPE html><div id=a></div><template>t<b>x</b></template><svg><template/></svg>', LIBXML_NOERROR);
$x = Dom\XMLDocument::createFromString('<r xmlns:h="http://www.w3.org/1999/xhtml"><h:p/><q/></r>');
$cases = [
  ['html div -> span', $h->getElementById('a'), $X, 'span'],
  ['html div -> null ns', $h->getElementById('a'), null, 'div'],
  ['html div -> empty ns', $h->getElementById('a'), '', 'div'],
  ['html div -> svg ns', $h->getElementById('a'), 'http://www.w3.org/2000/svg', 'div'],
  ['template -> div', $h->querySelector('template'), $X, 'div'],
  ['template -> x:template', $h->querySelector('template'), $X, 'x:template'],
  ['template -> TEMPLATE', $h->querySelector('template'), $X, 'TEMPLATE'],
  ['svg template -> g', $h->querySelector('svg')->firstChild, 'http://www.w3.org/2000/svg', 'g'],
  ['xml h:p -> xhtml div', $x->documentElement->firstChild, $X, 'h:div'],
  ['xml h:p -> none', $x->documentElement->firstChild, null, 'p'],
  ['xml q -> xhtml', $x->documentElement->lastChild, $X, 'q'],
  ['xml q -> urn', $x->documentElement->lastChild, 'urn:z', 'z:q'],
  ['attr id -> xhtml ns', $h->getElementById('a')->getAttributeNode('id'), $X, 'h:id'],
];
foreach ($cases as [$l, $n, $ns, $q]) {
  try { $n->rename($ns, $q); echo "$l: ok -> ", $n->nodeName, " {", $n->namespaceURI ?? 'null', "}\n"; }
  catch (Throwable $e) { echo "$l: ", get_class($e), "(", $e->getCode(), "): ", $e->getMessage(), " | still ", $n->nodeName, "\n"; }
}
echo $h->querySelector('template')?->innerHTML, "\n";
--EXPECT--
html div -> span: ok -> SPAN {http://www.w3.org/1999/xhtml}
html div -> null ns: DOMException(13): It is not possible to move an element out of the HTML namespace because the HTML namespace is tied to the HTMLElement class | still SPAN
html div -> empty ns: DOMException(13): It is not possible to move an element out of the HTML namespace because the HTML namespace is tied to the HTMLElement class | still SPAN
html div -> svg ns: DOMException(13): It is not possible to move an element out of the HTML namespace because the HTML namespace is tied to the HTMLElement class | still SPAN
template -> div: DOMException(13): It is not possible to rename the template element because it hosts a document fragment | still TEMPLATE
template -> x:template: ok -> X:TEMPLATE {http://www.w3.org/1999/xhtml}
template -> TEMPLATE: DOMException(13): It is not possible to rename the template element because it hosts a document fragment | still X:TEMPLATE
svg template -> g: ok -> g {http://www.w3.org/2000/svg}
xml h:p -> xhtml div: ok -> h:div {http://www.w3.org/1999/xhtml}
xml h:p -> none: DOMException(13): It is not possible to move an element out of the HTML namespace because the HTML namespace is tied to the HTMLElement class | still h:div
xml q -> xhtml: DOMException(13): It is not possible to move an element into the HTML namespace because the HTML namespace is tied to the HTMLElement class | still q
xml q -> urn: ok -> z:q {urn:z}
attr id -> xhtml ns: ok -> h:id {http://www.w3.org/1999/xhtml}
t<b>x</b>
