--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\Element::insertAdjacentHTML(): an HTML document parses the chunk as HTML, with a body context for a fragment parent or the html element
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
$P = [Dom\AdjacentPosition::BeforeBegin, Dom\AdjacentPosition::AfterBegin, Dom\AdjacentPosition::BeforeEnd, Dom\AdjacentPosition::AfterEnd];
$chunks = ['<td>c</td>x', '<br><p>a<b>b', '<tr><td>r', '<option>o', '<circle/>t', '<head></head><body>q', '<li id="n">l'];
foreach ($chunks as $chunk) {
  echo "### $chunk\n";
  foreach ([['html', fn($d) => $d->documentElement], ['body', fn($d) => $d->body], ['tr', fn($d) => $d->querySelector('tr')],
            ['select', fn($d) => $d->querySelector('select')], ['svg', fn($d) => $d->querySelector('svg')], ['template', fn($d) => $d->querySelector('template')]] as [$l, $pick]) {
    foreach ($P as $pos) {
      $d = Dom\HTMLDocument::createFromString('<!DOCTYPE html><table><tr><td>z</td></tr></table><select><option>s</option></select><svg><g/></svg><template>t</template>', LIBXML_NOERROR);
      $n = $pick($d);
      try { $n->insertAdjacentHTML($pos, $chunk); echo "$l/", $pos->name, ": ", str_replace("\n", '', $d->saveHtml($d->documentElement)), "\n"; }
      catch (Throwable $e) { echo "$l/", $pos->name, ": ", get_class($e), "(", $e->getCode(), ")\n"; }
    }
  }
  $d = Dom\HTMLDocument::createFromString('', LIBXML_NOERROR); $f = $d->createDocumentFragment(); $node = $f->appendChild($d->createElement('node'));
  $node->insertAdjacentHTML(Dom\AdjacentPosition::BeforeBegin, $chunk); echo "fragment parent: ", $d->saveHtml($f), "\n";
}
$x = Dom\XMLDocument::createFromString('<r><c/></r>');
try { $x->documentElement->firstChild->insertAdjacentHTML(Dom\AdjacentPosition::AfterEnd, '<a/><b>t</b>'); echo "xml: ", $x->saveXml($x->documentElement), "\n"; } catch (Throwable $e) { echo "xml: ", $e->getMessage(), "\n"; }
try { $x->documentElement->insertAdjacentHTML(Dom\AdjacentPosition::AfterBegin, '<br>'); } catch (Throwable $e) { echo "xml br: ", $e->getMessage(), "\n"; }
--EXPECT--
### <td>c</td>x
html/BeforeBegin: DOMException(7)
html/AfterBegin: <html>cx<head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
html/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body>cx</html>
html/AfterEnd: DOMException(7)
body/BeforeBegin: <html><head></head>cx<body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
body/AfterBegin: <html><head></head><body>cx<table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
body/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template>cx</body></html>
body/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body>cx</html>
tr/BeforeBegin: <html><head></head><body><table><tbody><tr><td>c</td></tr>x<tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/AfterBegin: <html><head></head><body><table><tbody><tr><td>c</td>x<td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td><td>c</td>x</tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr><tr><td>c</td></tr>x</tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table>cx<select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select>cx<option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option>cx</select><svg><g></g></svg><template>t</template></body></html>
select/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select>cx<svg><g></g></svg><template>t</template></body></html>
svg/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select>cx<svg><g></g></svg><template>t</template></body></html>
svg/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><td>c</td>x<g></g></svg><template>t</template></body></html>
svg/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g><td>c</td>x</svg><template>t</template></body></html>
svg/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg>cx<template>t</template></body></html>
template/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg>cx<template>t</template></body></html>
template/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
template/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
template/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template>cx</body></html>
fragment parent: cx<node></node>
### <br><p>a<b>b
html/BeforeBegin: DOMException(7)
html/AfterBegin: <html><br><p>a<b>b</b></p><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
html/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body><br><p>a<b>b</b></p></html>
html/AfterEnd: DOMException(7)
body/BeforeBegin: <html><head></head><br><p>a<b>b</b></p><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
body/AfterBegin: <html><head></head><body><br><p>a<b>b</b></p><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
body/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template><br><p>a<b>b</b></p></body></html>
body/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body><br><p>a<b>b</b></p></html>
tr/BeforeBegin: <html><head></head><body><table><tbody><br><p>a<b>b</b></p><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/AfterBegin: <html><head></head><body><table><tbody><tr><br><p>a<b>b</b></p><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td><br><p>a<b>b</b></p></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr><br><p>a<b>b</b></p></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><br><p>a<b>b</b></p><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><br><p>a<b>b</b></p><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option><br><p>a<b>b</b></p></select><svg><g></g></svg><template>t</template></body></html>
select/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><br><p>a<b>b</b></p><svg><g></g></svg><template>t</template></body></html>
svg/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><br><p>a<b>b</b></p><svg><g></g></svg><template>t</template></body></html>
svg/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><br><p>a<b>b</b></p><g></g></svg><template>t</template></body></html>
svg/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g><br><p>a<b>b</b></p></svg><template>t</template></body></html>
svg/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><br><p>a<b>b</b></p><template>t</template></body></html>
template/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><br><p>a<b>b</b></p><template>t</template></body></html>
template/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
template/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
template/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template><br><p>a<b>b</b></p></body></html>
fragment parent: <br><p>a<b>b</b></p><node></node>
### <tr><td>r
html/BeforeBegin: DOMException(7)
html/AfterBegin: <html>r<head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
html/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body>r</html>
html/AfterEnd: DOMException(7)
body/BeforeBegin: <html><head></head>r<body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
body/AfterBegin: <html><head></head><body>r<table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
body/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template>r</body></html>
body/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body>r</html>
tr/BeforeBegin: <html><head></head><body><table><tbody><tr><td>r</td></tr><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/AfterBegin: <html><head></head><body><table><tbody><tr><td>r</td><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td><td>r</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr><tr><td>r</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table>r<select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select>r<option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option>r</select><svg><g></g></svg><template>t</template></body></html>
select/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select>r<svg><g></g></svg><template>t</template></body></html>
svg/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select>r<svg><g></g></svg><template>t</template></body></html>
svg/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><tr><td>r</td></tr><g></g></svg><template>t</template></body></html>
svg/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g><tr><td>r</td></tr></svg><template>t</template></body></html>
svg/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg>r<template>t</template></body></html>
template/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg>r<template>t</template></body></html>
template/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
template/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
template/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template>r</body></html>
fragment parent: r<node></node>
### <option>o
html/BeforeBegin: DOMException(7)
html/AfterBegin: <html><option>o</option><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
html/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body><option>o</option></html>
html/AfterEnd: DOMException(7)
body/BeforeBegin: <html><head></head><option>o</option><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
body/AfterBegin: <html><head></head><body><option>o</option><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
body/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template><option>o</option></body></html>
body/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body><option>o</option></html>
tr/BeforeBegin: <html><head></head><body><table><tbody><option>o</option><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/AfterBegin: <html><head></head><body><table><tbody><tr><option>o</option><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td><option>o</option></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr><option>o</option></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><option>o</option><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>o</option><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option><option>o</option></select><svg><g></g></svg><template>t</template></body></html>
select/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><option>o</option><svg><g></g></svg><template>t</template></body></html>
svg/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><option>o</option><svg><g></g></svg><template>t</template></body></html>
svg/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><option>o</option><g></g></svg><template>t</template></body></html>
svg/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g><option>o</option></svg><template>t</template></body></html>
svg/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><option>o</option><template>t</template></body></html>
template/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><option>o</option><template>t</template></body></html>
template/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
template/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
template/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template><option>o</option></body></html>
fragment parent: <option>o</option><node></node>
### <circle/>t
html/BeforeBegin: DOMException(7)
html/AfterBegin: <html><circle>t</circle><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
html/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body><circle>t</circle></html>
html/AfterEnd: DOMException(7)
body/BeforeBegin: <html><head></head><circle>t</circle><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
body/AfterBegin: <html><head></head><body><circle>t</circle><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
body/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template><circle>t</circle></body></html>
body/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body><circle>t</circle></html>
tr/BeforeBegin: <html><head></head><body><table><tbody><circle>t</circle><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/AfterBegin: <html><head></head><body><table><tbody><tr><circle>t</circle><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td><circle>t</circle></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr><circle>t</circle></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><circle>t</circle><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><circle>t</circle><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option><circle>t</circle></select><svg><g></g></svg><template>t</template></body></html>
select/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><circle>t</circle><svg><g></g></svg><template>t</template></body></html>
svg/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><circle>t</circle><svg><g></g></svg><template>t</template></body></html>
svg/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><circle></circle>t<g></g></svg><template>t</template></body></html>
svg/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g><circle></circle>t</svg><template>t</template></body></html>
svg/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><circle>t</circle><template>t</template></body></html>
template/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><circle>t</circle><template>t</template></body></html>
template/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
template/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
template/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template><circle>t</circle></body></html>
fragment parent: <circle>t</circle><node></node>
### <head></head><body>q
html/BeforeBegin: DOMException(7)
html/AfterBegin: <html>q<head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
html/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body>q</html>
html/AfterEnd: DOMException(7)
body/BeforeBegin: <html><head></head>q<body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
body/AfterBegin: <html><head></head><body>q<table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
body/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template>q</body></html>
body/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body>q</html>
tr/BeforeBegin: <html><head></head><body><table><tbody>q<tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/AfterBegin: <html><head></head><body><table><tbody><tr>q<td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td>q</tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr>q</tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table>q<select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select>q<option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option>q</select><svg><g></g></svg><template>t</template></body></html>
select/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select>q<svg><g></g></svg><template>t</template></body></html>
svg/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select>q<svg><g></g></svg><template>t</template></body></html>
svg/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg>q<g></g></svg><template>t</template></body></html>
svg/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g>q</svg><template>t</template></body></html>
svg/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg>q<template>t</template></body></html>
template/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg>q<template>t</template></body></html>
template/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
template/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
template/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template>q</body></html>
fragment parent: q<node></node>
### <li id="n">l
html/BeforeBegin: DOMException(7)
html/AfterBegin: <html><li id="n">l</li><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
html/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body><li id="n">l</li></html>
html/AfterEnd: DOMException(7)
body/BeforeBegin: <html><head></head><li id="n">l</li><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
body/AfterBegin: <html><head></head><body><li id="n">l</li><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
body/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template><li id="n">l</li></body></html>
body/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body><li id="n">l</li></html>
tr/BeforeBegin: <html><head></head><body><table><tbody><li id="n">l</li><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/AfterBegin: <html><head></head><body><table><tbody><tr><li id="n">l</li><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td><li id="n">l</li></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
tr/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr><li id="n">l</li></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><li id="n">l</li><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><li id="n">l</li><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
select/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option><li id="n">l</li></select><svg><g></g></svg><template>t</template></body></html>
select/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><li id="n">l</li><svg><g></g></svg><template>t</template></body></html>
svg/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><li id="n">l</li><svg><g></g></svg><template>t</template></body></html>
svg/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><li id="n">l</li><g></g></svg><template>t</template></body></html>
svg/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g><li id="n">l</li></svg><template>t</template></body></html>
svg/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><li id="n">l</li><template>t</template></body></html>
template/BeforeBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><li id="n">l</li><template>t</template></body></html>
template/AfterBegin: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
template/BeforeEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template></body></html>
template/AfterEnd: <html><head></head><body><table><tbody><tr><td>z</td></tr></tbody></table><select><option>s</option></select><svg><g></g></svg><template>t</template><li id="n">l</li></body></html>
fragment parent: <li id="n">l</li><node></node>
xml: <r><c/><a/><b>t</b></r>
xml br: XML fragment is not well-formed
