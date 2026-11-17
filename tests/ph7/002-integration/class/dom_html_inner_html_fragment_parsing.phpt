--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: innerHTML/outerHTML run the HTML fragment parsing algorithm for their context element
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
$contexts = ['div', 'body', 'html', 'td', 'tr', 'tbody', 'table', 'colgroup', 'select', 'title', 'textarea',
    'style', 'script', 'plaintext', 'template', 'ul', 'b', 'svg', 'math', 'foreignObject'];
$snippets = ['x', '<br><p>a<b>c', '</p>x', '<td>c</td>', '<tr><td>c', 'a<table>b<tr><td>c</td></tr>d</table>e',
    '<col>', '</title>z', '<b>1<p>2</b>3', '<svg><circle/></svg><math><mi>x</mi></math>', '<circle r="1"/><b>t</b>',
    '<html a="1"><body b="2">t', '<head><title>t</title></head>', '<a>1<a>2', ' lead ', '<!-- c -->',
    '&amp;&lt;&#x41;', '<input type=hidden><input>', '<p><table>t', '<keygen>k'];
$ns = ['svg' => 'http://www.w3.org/2000/svg', 'foreignObject' => 'http://www.w3.org/2000/svg',
    'math' => 'http://www.w3.org/1998/Math/MathML'];
foreach (['<p>q</p>', '<!DOCTYPE html><p>q</p>'] as $src) {
    echo "## ", str_starts_with($src, '<!') ? "no-quirks" : "quirks", "\n";
    foreach ($contexts as $c) {
        foreach ($snippets as $i => $s) {
            if ($c === 'select' && in_array($i, [8, 18], true)) {
                continue;   /* the select's own rules: a whole-document matter */
            }
            $d = Dom\HTMLDocument::createFromString($src, LIBXML_NOERROR);
            $e = $d->createElementNS($ns[$c] ?? 'http://www.w3.org/1999/xhtml', $c);
            $d->body->append($e);
            $e->innerHTML = $s;
            $kids = [];
            foreach ($e->childNodes as $k) {
                $kids[] = $k->nodeName . ($k instanceof Dom\Element && $k->namespaceURI !== 'http://www.w3.org/1999/xhtml'
                    ? '{' . basename($k->namespaceURI) . '}' : '');
            }
            echo "$c #$i: ", str_replace("\n", '\n', $e->innerHTML), " | ", implode(',', $kids), "\n";
        }
    }
}

echo "## writers\n";
$d = Dom\HTMLDocument::createFromString('<!DOCTYPE html><div id="a"><span>s</span></div>', LIBXML_NOERROR);
$d->querySelector('span')->outerHTML = '<i id="new">n</i><br>tail';
echo "outer: ", $d->body->innerHTML, "\n";
echo "parsed id: ", $d->getElementById('new')?->tagName, "\n";
$f = $d->createDocumentFragment();
$el = $d->createElement('em');
$f->append($el);
$el->outerHTML = '<td>c</td><li>l';
echo "fragment parent: ", implode(',', array_map(fn($n) => $n->nodeName, iterator_to_array($f->childNodes))), "\n";
$d->body->innerHTML = '';
echo "empty: [", $d->body->innerHTML, "]\n";
$x = Dom\XMLDocument::createFromString('<r><c/></r>');
try {
    $x->documentElement->innerHTML = '<br><p>a';
} catch (DOMException $e) {
    echo "XML document: ", $e->getMessage(), "\n";
}
$e = Dom\HTMLDocument::createEmpty();
$e->append($b = $e->createElement('body'));
$b->innerHTML = '<p>a<table></table>';
echo "built empty: ", $b->innerHTML, "\n";
--EXPECT--
## quirks
div #0: x | #text
div #1: <br><p>a<b>c</b></p> | BR,P
div #2: <p></p>x | P,#text
div #3: c | #text
div #4: c | #text
div #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
div #6:  | 
div #7: z | #text
div #8: <b>1</b><p><b>2</b>3</p> | B,P
div #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
div #10: <circle r="1"><b>t</b></circle> | CIRCLE
div #11: t | #text
div #12: <title>t</title> | TITLE
div #13: <a>1</a><a>2</a> | A,A
div #14:  lead  | #text
div #15: <!-- c --> | #comment
div #16: &amp;&lt;A | #text
div #17: <input type="hidden"><input> | INPUT,INPUT
div #18: <p>t<table></table></p> | P
div #19: <keygen>k | KEYGEN,#text
body #0: x | #text
body #1: <br><p>a<b>c</b></p> | BR,P
body #2: <p></p>x | P,#text
body #3: c | #text
body #4: c | #text
body #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
body #6:  | 
body #7: z | #text
body #8: <b>1</b><p><b>2</b>3</p> | B,P
body #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
body #10: <circle r="1"><b>t</b></circle> | CIRCLE
body #11: t | #text
body #12: <title>t</title> | TITLE
body #13: <a>1</a><a>2</a> | A,A
body #14:  lead  | #text
body #15: <!-- c --> | #comment
body #16: &amp;&lt;A | #text
body #17: <input type="hidden"><input> | INPUT,INPUT
body #18: <p>t<table></table></p> | P
body #19: <keygen>k | KEYGEN,#text
html #0: <head></head><body>x</body> | HEAD,BODY
html #1: <head></head><body><br><p>a<b>c</b></p></body> | HEAD,BODY
html #2: <head></head><body>x</body> | HEAD,BODY
html #3: <head></head><body>c</body> | HEAD,BODY
html #4: <head></head><body>c</body> | HEAD,BODY
html #5: <head></head><body>abd<table><tbody><tr><td>c</td></tr></tbody></table>e</body> | HEAD,BODY
html #6: <head></head><body></body> | HEAD,BODY
html #7: <head></head><body>z</body> | HEAD,BODY
html #8: <head></head><body><b>1</b><p><b>2</b>3</p></body> | HEAD,BODY
html #9: <head></head><body><svg><circle></circle></svg><math><mi>x</mi></math></body> | HEAD,BODY
html #10: <head></head><body><circle r="1"><b>t</b></circle></body> | HEAD,BODY
html #11: <head></head><body b="2">t</body> | HEAD,BODY
html #12: <head><title>t</title></head><body></body> | HEAD,BODY
html #13: <head></head><body><a>1</a><a>2</a></body> | HEAD,BODY
html #14: <head></head><body>lead </body> | HEAD,BODY
html #15: <!-- c --><head></head><body></body> | #comment,HEAD,BODY
html #16: <head></head><body>&amp;&lt;A</body> | HEAD,BODY
html #17: <head></head><body><input type="hidden"><input></body> | HEAD,BODY
html #18: <head></head><body><p>t<table></table></p></body> | HEAD,BODY
html #19: <head></head><body><keygen>k</body> | HEAD,BODY
td #0: x | #text
td #1: <br><p>a<b>c</b></p> | BR,P
td #2: <p></p>x | P,#text
td #3: c | #text
td #4: c | #text
td #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
td #6:  | 
td #7: z | #text
td #8: <b>1</b><p><b>2</b>3</p> | B,P
td #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
td #10: <circle r="1"><b>t</b></circle> | CIRCLE
td #11: t | #text
td #12: <title>t</title> | TITLE
td #13: <a>1</a><a>2</a> | A,A
td #14:  lead  | #text
td #15: <!-- c --> | #comment
td #16: &amp;&lt;A | #text
td #17: <input type="hidden"><input> | INPUT,INPUT
td #18: <p>t<table></table></p> | P
td #19: <keygen>k | KEYGEN,#text
tr #0: x | #text
tr #1: <br><p>a<b>c</b></p> | BR,P
tr #2: <p></p>x | P,#text
tr #3: <td>c</td> | TD
tr #4: <td>c</td> | TD
tr #5: ab<td>c</td>de | #text,TD,#text
tr #6:  | 
tr #7: z | #text
tr #8: <b>1</b><p><b>2</b>3</p> | B,P
tr #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
tr #10: <circle r="1"><b>t</b></circle> | CIRCLE
tr #11: t | #text
tr #12: <title>t</title> | TITLE
tr #13: <a>1</a><a>2</a> | A,A
tr #14:  lead  | #text
tr #15: <!-- c --> | #comment
tr #16: &amp;&lt;A | #text
tr #17: <input type="hidden"><input> | INPUT,INPUT
tr #18: <p>t</p> | P
tr #19: <keygen>k | KEYGEN,#text
tbody #0: x | #text
tbody #1: <br><p>a<b>c</b></p> | BR,P
tbody #2: <p></p>x | P,#text
tbody #3: <tr><td>c</td></tr> | TR
tbody #4: <tr><td>c</td></tr> | TR
tbody #5: ab<tr><td>c</td></tr>de | #text,TR,#text
tbody #6:  | 
tbody #7: z | #text
tbody #8: <b>1</b><p><b>2</b>3</p> | B,P
tbody #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
tbody #10: <circle r="1"><b>t</b></circle> | CIRCLE
tbody #11: t | #text
tbody #12: <title>t</title> | TITLE
tbody #13: <a>1</a><a>2</a> | A,A
tbody #14:  lead  | #text
tbody #15: <!-- c --> | #comment
tbody #16: &amp;&lt;A | #text
tbody #17: <input type="hidden"><input> | INPUT,INPUT
tbody #18: <p>t</p> | P
tbody #19: <keygen>k | KEYGEN,#text
table #0: x | #text
table #1: <br><p>a<b>c</b></p> | BR,P
table #2: <p></p>x | P,#text
table #3: <tbody><tr><td>c</td></tr></tbody> | TBODY
table #4: <tbody><tr><td>c</td></tr></tbody> | TBODY
table #5: ab<tbody><tr><td>c</td></tr></tbody>de | #text,TBODY,#text
table #6: <colgroup><col></colgroup> | COLGROUP
table #7: z | #text
table #8: <b>1</b><p><b>2</b>3</p> | B,P
table #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
table #10: <circle r="1"><b>t</b></circle> | CIRCLE
table #11: t | #text
table #12: <title>t</title> | TITLE
table #13: <a>1</a><a>2</a> | A,A
table #14:  lead  | #text
table #15: <!-- c --> | #comment
table #16: &amp;&lt;A | #text
table #17: <input type="hidden"><input> | INPUT,INPUT
table #18: <p>t</p> | P
table #19: <keygen>k | KEYGEN,#text
colgroup #0:  | 
colgroup #1:  | 
colgroup #2:  | 
colgroup #3:  | 
colgroup #4:  | 
colgroup #5:  | 
colgroup #6: <col> | COL
colgroup #7:  | 
colgroup #8:  | 
colgroup #9:  | 
colgroup #10:  | 
colgroup #11:  | 
colgroup #12:  | 
colgroup #13:  | 
colgroup #14:   | #text
colgroup #15: <!-- c --> | #comment
colgroup #16:  | 
colgroup #17:  | 
colgroup #18:  | 
colgroup #19:  | 
select #0: x | #text
select #1: <br><p>a<b>c</b></p> | BR,P
select #2: <p></p>x | P,#text
select #3: c | #text
select #4: c | #text
select #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
select #6:  | 
select #7: z | #text
select #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
select #10: <circle r="1"><b>t</b></circle> | CIRCLE
select #11: t | #text
select #12: <title>t</title> | TITLE
select #13: <a>1</a><a>2</a> | A,A
select #14:  lead  | #text
select #15: <!-- c --> | #comment
select #16: &amp;&lt;A | #text
select #17:  | 
select #19: <keygen>k | KEYGEN,#text
title #0: x | #text
title #1: &lt;br&gt;&lt;p&gt;a&lt;b&gt;c | #text
title #2: &lt;/p&gt;x | #text
title #3: &lt;td&gt;c&lt;/td&gt; | #text
title #4: &lt;tr&gt;&lt;td&gt;c | #text
title #5: a&lt;table&gt;b&lt;tr&gt;&lt;td&gt;c&lt;/td&gt;&lt;/tr&gt;d&lt;/table&gt;e | #text
title #6: &lt;col&gt; | #text
title #7: &lt;/title&gt;z | #text
title #8: &lt;b&gt;1&lt;p&gt;2&lt;/b&gt;3 | #text
title #9: &lt;svg&gt;&lt;circle/&gt;&lt;/svg&gt;&lt;math&gt;&lt;mi&gt;x&lt;/mi&gt;&lt;/math&gt; | #text
title #10: &lt;circle r="1"/&gt;&lt;b&gt;t&lt;/b&gt; | #text
title #11: &lt;html a="1"&gt;&lt;body b="2"&gt;t | #text
title #12: &lt;head&gt;&lt;title&gt;t&lt;/title&gt;&lt;/head&gt; | #text
title #13: &lt;a&gt;1&lt;a&gt;2 | #text
title #14:  lead  | #text
title #15: &lt;!-- c --&gt; | #text
title #16: &amp;&lt;A | #text
title #17: &lt;input type=hidden&gt;&lt;input&gt; | #text
title #18: &lt;p&gt;&lt;table&gt;t | #text
title #19: &lt;keygen&gt;k | #text
textarea #0: x | #text
textarea #1: &lt;br&gt;&lt;p&gt;a&lt;b&gt;c | #text
textarea #2: &lt;/p&gt;x | #text
textarea #3: &lt;td&gt;c&lt;/td&gt; | #text
textarea #4: &lt;tr&gt;&lt;td&gt;c | #text
textarea #5: a&lt;table&gt;b&lt;tr&gt;&lt;td&gt;c&lt;/td&gt;&lt;/tr&gt;d&lt;/table&gt;e | #text
textarea #6: &lt;col&gt; | #text
textarea #7: &lt;/title&gt;z | #text
textarea #8: &lt;b&gt;1&lt;p&gt;2&lt;/b&gt;3 | #text
textarea #9: &lt;svg&gt;&lt;circle/&gt;&lt;/svg&gt;&lt;math&gt;&lt;mi&gt;x&lt;/mi&gt;&lt;/math&gt; | #text
textarea #10: &lt;circle r="1"/&gt;&lt;b&gt;t&lt;/b&gt; | #text
textarea #11: &lt;html a="1"&gt;&lt;body b="2"&gt;t | #text
textarea #12: &lt;head&gt;&lt;title&gt;t&lt;/title&gt;&lt;/head&gt; | #text
textarea #13: &lt;a&gt;1&lt;a&gt;2 | #text
textarea #14:  lead  | #text
textarea #15: &lt;!-- c --&gt; | #text
textarea #16: &amp;&lt;A | #text
textarea #17: &lt;input type=hidden&gt;&lt;input&gt; | #text
textarea #18: &lt;p&gt;&lt;table&gt;t | #text
textarea #19: &lt;keygen&gt;k | #text
style #0: x | #text
style #1: <br><p>a<b>c | #text
style #2: </p>x | #text
style #3: <td>c</td> | #text
style #4: <tr><td>c | #text
style #5: a<table>b<tr><td>c</td></tr>d</table>e | #text
style #6: <col> | #text
style #7: </title>z | #text
style #8: <b>1<p>2</b>3 | #text
style #9: <svg><circle/></svg><math><mi>x</mi></math> | #text
style #10: <circle r="1"/><b>t</b> | #text
style #11: <html a="1"><body b="2">t | #text
style #12: <head><title>t</title></head> | #text
style #13: <a>1<a>2 | #text
style #14:  lead  | #text
style #15: <!-- c --> | #text
style #16: &amp;&lt;&#x41; | #text
style #17: <input type=hidden><input> | #text
style #18: <p><table>t | #text
style #19: <keygen>k | #text
script #0: x | #text
script #1: <br><p>a<b>c | #text
script #2: </p>x | #text
script #3: <td>c</td> | #text
script #4: <tr><td>c | #text
script #5: a<table>b<tr><td>c</td></tr>d</table>e | #text
script #6: <col> | #text
script #7: </title>z | #text
script #8: <b>1<p>2</b>3 | #text
script #9: <svg><circle/></svg><math><mi>x</mi></math> | #text
script #10: <circle r="1"/><b>t</b> | #text
script #11: <html a="1"><body b="2">t | #text
script #12: <head><title>t</title></head> | #text
script #13: <a>1<a>2 | #text
script #14:  lead  | #text
script #15: <!-- c --> | #text
script #16: &amp;&lt;&#x41; | #text
script #17: <input type=hidden><input> | #text
script #18: <p><table>t | #text
script #19: <keygen>k | #text
plaintext #0: x | #text
plaintext #1: <br><p>a<b>c | #text
plaintext #2: </p>x | #text
plaintext #3: <td>c</td> | #text
plaintext #4: <tr><td>c | #text
plaintext #5: a<table>b<tr><td>c</td></tr>d</table>e | #text
plaintext #6: <col> | #text
plaintext #7: </title>z | #text
plaintext #8: <b>1<p>2</b>3 | #text
plaintext #9: <svg><circle/></svg><math><mi>x</mi></math> | #text
plaintext #10: <circle r="1"/><b>t</b> | #text
plaintext #11: <html a="1"><body b="2">t | #text
plaintext #12: <head><title>t</title></head> | #text
plaintext #13: <a>1<a>2 | #text
plaintext #14:  lead  | #text
plaintext #15: <!-- c --> | #text
plaintext #16: &amp;&lt;&#x41; | #text
plaintext #17: <input type=hidden><input> | #text
plaintext #18: <p><table>t | #text
plaintext #19: <keygen>k | #text
template #0: x | 
template #1: <br><p>a<b>c</b></p> | 
template #2: x | 
template #3: <td>c</td> | 
template #4: <tr><td>c</td></tr> | 
template #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | 
template #6: <col> | 
template #7: z | 
template #8: <b>1</b><p><b>2</b>3</p> | 
template #9: <svg><circle></circle></svg><math><mi>x</mi></math> | 
template #10: <circle r="1"><b>t</b></circle> | 
template #11: t | 
template #12: <title>t</title> | 
template #13: <a>1</a><a>2</a> | 
template #14:  lead  | 
template #15: <!-- c --> | 
template #16: &amp;&lt;A | 
template #17: <input type="hidden"><input> | 
template #18: <p>t<table></table></p> | 
template #19: <keygen>k | 
ul #0: x | #text
ul #1: <br><p>a<b>c</b></p> | BR,P
ul #2: <p></p>x | P,#text
ul #3: c | #text
ul #4: c | #text
ul #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
ul #6:  | 
ul #7: z | #text
ul #8: <b>1</b><p><b>2</b>3</p> | B,P
ul #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
ul #10: <circle r="1"><b>t</b></circle> | CIRCLE
ul #11: t | #text
ul #12: <title>t</title> | TITLE
ul #13: <a>1</a><a>2</a> | A,A
ul #14:  lead  | #text
ul #15: <!-- c --> | #comment
ul #16: &amp;&lt;A | #text
ul #17: <input type="hidden"><input> | INPUT,INPUT
ul #18: <p>t<table></table></p> | P
ul #19: <keygen>k | KEYGEN,#text
b #0: x | #text
b #1: <br><p>a<b>c</b></p> | BR,P
b #2: <p></p>x | P,#text
b #3: c | #text
b #4: c | #text
b #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
b #6:  | 
b #7: z | #text
b #8: <b>1</b><p><b>2</b>3</p> | B,P
b #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
b #10: <circle r="1"><b>t</b></circle> | CIRCLE
b #11: t | #text
b #12: <title>t</title> | TITLE
b #13: <a>1</a><a>2</a> | A,A
b #14:  lead  | #text
b #15: <!-- c --> | #comment
b #16: &amp;&lt;A | #text
b #17: <input type="hidden"><input> | INPUT,INPUT
b #18: <p>t<table></table></p> | P
b #19: <keygen>k | KEYGEN,#text
svg #0: x | #text
svg #1: <br><p>a<b>c</b></p> | BR,P
svg #2: <p></p>x | P,#text
svg #3: <td>c</td> | td{svg}
svg #4: <tr><td>c</td></tr> | tr{svg}
svg #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
svg #6: <col></col> | col{svg}
svg #7: z | #text
svg #8: <b>1</b><p><b>2</b>3</p> | B,P
svg #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{svg}
svg #10: <circle r="1"></circle><b>t</b> | circle{svg},B
svg #11: <html a="1"></html>t | html{svg},#text
svg #12: <title>t</title> | title{svg}
svg #13: <a>1<a>2</a></a> | a{svg}
svg #14:  lead  | #text
svg #15: <!-- c --> | #comment
svg #16: &amp;&lt;A | #text
svg #17: <input type="hidden"><input></input></input> | input{svg}
svg #18: <p>t<table></table></p> | P
svg #19: <keygen>k</keygen> | keygen{svg}
math #0: x | #text
math #1: <br><p>a<b>c</b></p> | BR,P
math #2: <p></p>x | P,#text
math #3: <td>c</td> | td{MathML}
math #4: <tr><td>c</td></tr> | tr{MathML}
math #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
math #6: <col></col> | col{MathML}
math #7: z | #text
math #8: <b>1</b><p><b>2</b>3</p> | B,P
math #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{MathML},math{MathML}
math #10: <circle r="1"></circle><b>t</b> | circle{MathML},B
math #11: <html a="1"></html>t | html{MathML},#text
math #12: <title>t</title> | title{MathML}
math #13: <a>1<a>2</a></a> | a{MathML}
math #14:  lead  | #text
math #15: <!-- c --> | #comment
math #16: &amp;&lt;A | #text
math #17: <input type="hidden"><input></input></input> | input{MathML}
math #18: <p>t<table></table></p> | P
math #19: <keygen>k</keygen> | keygen{MathML}
foreignObject #0: x | #text
foreignObject #1: <br><p>a<b>c</b></p> | BR,P
foreignObject #2: <p></p>x | P,#text
foreignObject #3: c | #text
foreignObject #4: c | #text
foreignObject #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
foreignObject #6:  | 
foreignObject #7: z | #text
foreignObject #8: <b>1</b><p><b>2</b>3</p> | B,P
foreignObject #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
foreignObject #10: <circle r="1"><b>t</b></circle> | CIRCLE
foreignObject #11: t | #text
foreignObject #12: <title>t</title> | TITLE
foreignObject #13: <a>1</a><a>2</a> | A,A
foreignObject #14:  lead  | #text
foreignObject #15: <!-- c --> | #comment
foreignObject #16: &amp;&lt;A | #text
foreignObject #17: <input type="hidden"><input> | INPUT,INPUT
foreignObject #18: <p>t<table></table></p> | P
foreignObject #19: <keygen>k | KEYGEN,#text
## no-quirks
div #0: x | #text
div #1: <br><p>a<b>c</b></p> | BR,P
div #2: <p></p>x | P,#text
div #3: c | #text
div #4: c | #text
div #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
div #6:  | 
div #7: z | #text
div #8: <b>1</b><p><b>2</b>3</p> | B,P
div #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
div #10: <circle r="1"><b>t</b></circle> | CIRCLE
div #11: t | #text
div #12: <title>t</title> | TITLE
div #13: <a>1</a><a>2</a> | A,A
div #14:  lead  | #text
div #15: <!-- c --> | #comment
div #16: &amp;&lt;A | #text
div #17: <input type="hidden"><input> | INPUT,INPUT
div #18: <p></p>t<table></table> | P,#text,TABLE
div #19: <keygen>k | KEYGEN,#text
body #0: x | #text
body #1: <br><p>a<b>c</b></p> | BR,P
body #2: <p></p>x | P,#text
body #3: c | #text
body #4: c | #text
body #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
body #6:  | 
body #7: z | #text
body #8: <b>1</b><p><b>2</b>3</p> | B,P
body #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
body #10: <circle r="1"><b>t</b></circle> | CIRCLE
body #11: t | #text
body #12: <title>t</title> | TITLE
body #13: <a>1</a><a>2</a> | A,A
body #14:  lead  | #text
body #15: <!-- c --> | #comment
body #16: &amp;&lt;A | #text
body #17: <input type="hidden"><input> | INPUT,INPUT
body #18: <p></p>t<table></table> | P,#text,TABLE
body #19: <keygen>k | KEYGEN,#text
html #0: <head></head><body>x</body> | HEAD,BODY
html #1: <head></head><body><br><p>a<b>c</b></p></body> | HEAD,BODY
html #2: <head></head><body>x</body> | HEAD,BODY
html #3: <head></head><body>c</body> | HEAD,BODY
html #4: <head></head><body>c</body> | HEAD,BODY
html #5: <head></head><body>abd<table><tbody><tr><td>c</td></tr></tbody></table>e</body> | HEAD,BODY
html #6: <head></head><body></body> | HEAD,BODY
html #7: <head></head><body>z</body> | HEAD,BODY
html #8: <head></head><body><b>1</b><p><b>2</b>3</p></body> | HEAD,BODY
html #9: <head></head><body><svg><circle></circle></svg><math><mi>x</mi></math></body> | HEAD,BODY
html #10: <head></head><body><circle r="1"><b>t</b></circle></body> | HEAD,BODY
html #11: <head></head><body b="2">t</body> | HEAD,BODY
html #12: <head><title>t</title></head><body></body> | HEAD,BODY
html #13: <head></head><body><a>1</a><a>2</a></body> | HEAD,BODY
html #14: <head></head><body>lead </body> | HEAD,BODY
html #15: <!-- c --><head></head><body></body> | #comment,HEAD,BODY
html #16: <head></head><body>&amp;&lt;A</body> | HEAD,BODY
html #17: <head></head><body><input type="hidden"><input></body> | HEAD,BODY
html #18: <head></head><body><p></p>t<table></table></body> | HEAD,BODY
html #19: <head></head><body><keygen>k</body> | HEAD,BODY
td #0: x | #text
td #1: <br><p>a<b>c</b></p> | BR,P
td #2: <p></p>x | P,#text
td #3: c | #text
td #4: c | #text
td #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
td #6:  | 
td #7: z | #text
td #8: <b>1</b><p><b>2</b>3</p> | B,P
td #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
td #10: <circle r="1"><b>t</b></circle> | CIRCLE
td #11: t | #text
td #12: <title>t</title> | TITLE
td #13: <a>1</a><a>2</a> | A,A
td #14:  lead  | #text
td #15: <!-- c --> | #comment
td #16: &amp;&lt;A | #text
td #17: <input type="hidden"><input> | INPUT,INPUT
td #18: <p></p>t<table></table> | P,#text,TABLE
td #19: <keygen>k | KEYGEN,#text
tr #0: x | #text
tr #1: <br><p>a<b>c</b></p> | BR,P
tr #2: <p></p>x | P,#text
tr #3: <td>c</td> | TD
tr #4: <td>c</td> | TD
tr #5: ab<td>c</td>de | #text,TD,#text
tr #6:  | 
tr #7: z | #text
tr #8: <b>1</b><p><b>2</b>3</p> | B,P
tr #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
tr #10: <circle r="1"><b>t</b></circle> | CIRCLE
tr #11: t | #text
tr #12: <title>t</title> | TITLE
tr #13: <a>1</a><a>2</a> | A,A
tr #14:  lead  | #text
tr #15: <!-- c --> | #comment
tr #16: &amp;&lt;A | #text
tr #17: <input type="hidden"><input> | INPUT,INPUT
tr #18: <p>t</p> | P
tr #19: <keygen>k | KEYGEN,#text
tbody #0: x | #text
tbody #1: <br><p>a<b>c</b></p> | BR,P
tbody #2: <p></p>x | P,#text
tbody #3: <tr><td>c</td></tr> | TR
tbody #4: <tr><td>c</td></tr> | TR
tbody #5: ab<tr><td>c</td></tr>de | #text,TR,#text
tbody #6:  | 
tbody #7: z | #text
tbody #8: <b>1</b><p><b>2</b>3</p> | B,P
tbody #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
tbody #10: <circle r="1"><b>t</b></circle> | CIRCLE
tbody #11: t | #text
tbody #12: <title>t</title> | TITLE
tbody #13: <a>1</a><a>2</a> | A,A
tbody #14:  lead  | #text
tbody #15: <!-- c --> | #comment
tbody #16: &amp;&lt;A | #text
tbody #17: <input type="hidden"><input> | INPUT,INPUT
tbody #18: <p>t</p> | P
tbody #19: <keygen>k | KEYGEN,#text
table #0: x | #text
table #1: <br><p>a<b>c</b></p> | BR,P
table #2: <p></p>x | P,#text
table #3: <tbody><tr><td>c</td></tr></tbody> | TBODY
table #4: <tbody><tr><td>c</td></tr></tbody> | TBODY
table #5: ab<tbody><tr><td>c</td></tr></tbody>de | #text,TBODY,#text
table #6: <colgroup><col></colgroup> | COLGROUP
table #7: z | #text
table #8: <b>1</b><p><b>2</b>3</p> | B,P
table #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
table #10: <circle r="1"><b>t</b></circle> | CIRCLE
table #11: t | #text
table #12: <title>t</title> | TITLE
table #13: <a>1</a><a>2</a> | A,A
table #14:  lead  | #text
table #15: <!-- c --> | #comment
table #16: &amp;&lt;A | #text
table #17: <input type="hidden"><input> | INPUT,INPUT
table #18: <p>t</p> | P
table #19: <keygen>k | KEYGEN,#text
colgroup #0:  | 
colgroup #1:  | 
colgroup #2:  | 
colgroup #3:  | 
colgroup #4:  | 
colgroup #5:  | 
colgroup #6: <col> | COL
colgroup #7:  | 
colgroup #8:  | 
colgroup #9:  | 
colgroup #10:  | 
colgroup #11:  | 
colgroup #12:  | 
colgroup #13:  | 
colgroup #14:   | #text
colgroup #15: <!-- c --> | #comment
colgroup #16:  | 
colgroup #17:  | 
colgroup #18:  | 
colgroup #19:  | 
select #0: x | #text
select #1: <br><p>a<b>c</b></p> | BR,P
select #2: <p></p>x | P,#text
select #3: c | #text
select #4: c | #text
select #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
select #6:  | 
select #7: z | #text
select #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
select #10: <circle r="1"><b>t</b></circle> | CIRCLE
select #11: t | #text
select #12: <title>t</title> | TITLE
select #13: <a>1</a><a>2</a> | A,A
select #14:  lead  | #text
select #15: <!-- c --> | #comment
select #16: &amp;&lt;A | #text
select #17:  | 
select #19: <keygen>k | KEYGEN,#text
title #0: x | #text
title #1: &lt;br&gt;&lt;p&gt;a&lt;b&gt;c | #text
title #2: &lt;/p&gt;x | #text
title #3: &lt;td&gt;c&lt;/td&gt; | #text
title #4: &lt;tr&gt;&lt;td&gt;c | #text
title #5: a&lt;table&gt;b&lt;tr&gt;&lt;td&gt;c&lt;/td&gt;&lt;/tr&gt;d&lt;/table&gt;e | #text
title #6: &lt;col&gt; | #text
title #7: &lt;/title&gt;z | #text
title #8: &lt;b&gt;1&lt;p&gt;2&lt;/b&gt;3 | #text
title #9: &lt;svg&gt;&lt;circle/&gt;&lt;/svg&gt;&lt;math&gt;&lt;mi&gt;x&lt;/mi&gt;&lt;/math&gt; | #text
title #10: &lt;circle r="1"/&gt;&lt;b&gt;t&lt;/b&gt; | #text
title #11: &lt;html a="1"&gt;&lt;body b="2"&gt;t | #text
title #12: &lt;head&gt;&lt;title&gt;t&lt;/title&gt;&lt;/head&gt; | #text
title #13: &lt;a&gt;1&lt;a&gt;2 | #text
title #14:  lead  | #text
title #15: &lt;!-- c --&gt; | #text
title #16: &amp;&lt;A | #text
title #17: &lt;input type=hidden&gt;&lt;input&gt; | #text
title #18: &lt;p&gt;&lt;table&gt;t | #text
title #19: &lt;keygen&gt;k | #text
textarea #0: x | #text
textarea #1: &lt;br&gt;&lt;p&gt;a&lt;b&gt;c | #text
textarea #2: &lt;/p&gt;x | #text
textarea #3: &lt;td&gt;c&lt;/td&gt; | #text
textarea #4: &lt;tr&gt;&lt;td&gt;c | #text
textarea #5: a&lt;table&gt;b&lt;tr&gt;&lt;td&gt;c&lt;/td&gt;&lt;/tr&gt;d&lt;/table&gt;e | #text
textarea #6: &lt;col&gt; | #text
textarea #7: &lt;/title&gt;z | #text
textarea #8: &lt;b&gt;1&lt;p&gt;2&lt;/b&gt;3 | #text
textarea #9: &lt;svg&gt;&lt;circle/&gt;&lt;/svg&gt;&lt;math&gt;&lt;mi&gt;x&lt;/mi&gt;&lt;/math&gt; | #text
textarea #10: &lt;circle r="1"/&gt;&lt;b&gt;t&lt;/b&gt; | #text
textarea #11: &lt;html a="1"&gt;&lt;body b="2"&gt;t | #text
textarea #12: &lt;head&gt;&lt;title&gt;t&lt;/title&gt;&lt;/head&gt; | #text
textarea #13: &lt;a&gt;1&lt;a&gt;2 | #text
textarea #14:  lead  | #text
textarea #15: &lt;!-- c --&gt; | #text
textarea #16: &amp;&lt;A | #text
textarea #17: &lt;input type=hidden&gt;&lt;input&gt; | #text
textarea #18: &lt;p&gt;&lt;table&gt;t | #text
textarea #19: &lt;keygen&gt;k | #text
style #0: x | #text
style #1: <br><p>a<b>c | #text
style #2: </p>x | #text
style #3: <td>c</td> | #text
style #4: <tr><td>c | #text
style #5: a<table>b<tr><td>c</td></tr>d</table>e | #text
style #6: <col> | #text
style #7: </title>z | #text
style #8: <b>1<p>2</b>3 | #text
style #9: <svg><circle/></svg><math><mi>x</mi></math> | #text
style #10: <circle r="1"/><b>t</b> | #text
style #11: <html a="1"><body b="2">t | #text
style #12: <head><title>t</title></head> | #text
style #13: <a>1<a>2 | #text
style #14:  lead  | #text
style #15: <!-- c --> | #text
style #16: &amp;&lt;&#x41; | #text
style #17: <input type=hidden><input> | #text
style #18: <p><table>t | #text
style #19: <keygen>k | #text
script #0: x | #text
script #1: <br><p>a<b>c | #text
script #2: </p>x | #text
script #3: <td>c</td> | #text
script #4: <tr><td>c | #text
script #5: a<table>b<tr><td>c</td></tr>d</table>e | #text
script #6: <col> | #text
script #7: </title>z | #text
script #8: <b>1<p>2</b>3 | #text
script #9: <svg><circle/></svg><math><mi>x</mi></math> | #text
script #10: <circle r="1"/><b>t</b> | #text
script #11: <html a="1"><body b="2">t | #text
script #12: <head><title>t</title></head> | #text
script #13: <a>1<a>2 | #text
script #14:  lead  | #text
script #15: <!-- c --> | #text
script #16: &amp;&lt;&#x41; | #text
script #17: <input type=hidden><input> | #text
script #18: <p><table>t | #text
script #19: <keygen>k | #text
plaintext #0: x | #text
plaintext #1: <br><p>a<b>c | #text
plaintext #2: </p>x | #text
plaintext #3: <td>c</td> | #text
plaintext #4: <tr><td>c | #text
plaintext #5: a<table>b<tr><td>c</td></tr>d</table>e | #text
plaintext #6: <col> | #text
plaintext #7: </title>z | #text
plaintext #8: <b>1<p>2</b>3 | #text
plaintext #9: <svg><circle/></svg><math><mi>x</mi></math> | #text
plaintext #10: <circle r="1"/><b>t</b> | #text
plaintext #11: <html a="1"><body b="2">t | #text
plaintext #12: <head><title>t</title></head> | #text
plaintext #13: <a>1<a>2 | #text
plaintext #14:  lead  | #text
plaintext #15: <!-- c --> | #text
plaintext #16: &amp;&lt;&#x41; | #text
plaintext #17: <input type=hidden><input> | #text
plaintext #18: <p><table>t | #text
plaintext #19: <keygen>k | #text
template #0: x | 
template #1: <br><p>a<b>c</b></p> | 
template #2: x | 
template #3: <td>c</td> | 
template #4: <tr><td>c</td></tr> | 
template #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | 
template #6: <col> | 
template #7: z | 
template #8: <b>1</b><p><b>2</b>3</p> | 
template #9: <svg><circle></circle></svg><math><mi>x</mi></math> | 
template #10: <circle r="1"><b>t</b></circle> | 
template #11: t | 
template #12: <title>t</title> | 
template #13: <a>1</a><a>2</a> | 
template #14:  lead  | 
template #15: <!-- c --> | 
template #16: &amp;&lt;A | 
template #17: <input type="hidden"><input> | 
template #18: <p></p>t<table></table> | 
template #19: <keygen>k | 
ul #0: x | #text
ul #1: <br><p>a<b>c</b></p> | BR,P
ul #2: <p></p>x | P,#text
ul #3: c | #text
ul #4: c | #text
ul #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
ul #6:  | 
ul #7: z | #text
ul #8: <b>1</b><p><b>2</b>3</p> | B,P
ul #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
ul #10: <circle r="1"><b>t</b></circle> | CIRCLE
ul #11: t | #text
ul #12: <title>t</title> | TITLE
ul #13: <a>1</a><a>2</a> | A,A
ul #14:  lead  | #text
ul #15: <!-- c --> | #comment
ul #16: &amp;&lt;A | #text
ul #17: <input type="hidden"><input> | INPUT,INPUT
ul #18: <p></p>t<table></table> | P,#text,TABLE
ul #19: <keygen>k | KEYGEN,#text
b #0: x | #text
b #1: <br><p>a<b>c</b></p> | BR,P
b #2: <p></p>x | P,#text
b #3: c | #text
b #4: c | #text
b #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
b #6:  | 
b #7: z | #text
b #8: <b>1</b><p><b>2</b>3</p> | B,P
b #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
b #10: <circle r="1"><b>t</b></circle> | CIRCLE
b #11: t | #text
b #12: <title>t</title> | TITLE
b #13: <a>1</a><a>2</a> | A,A
b #14:  lead  | #text
b #15: <!-- c --> | #comment
b #16: &amp;&lt;A | #text
b #17: <input type="hidden"><input> | INPUT,INPUT
b #18: <p></p>t<table></table> | P,#text,TABLE
b #19: <keygen>k | KEYGEN,#text
svg #0: x | #text
svg #1: <br><p>a<b>c</b></p> | BR,P
svg #2: <p></p>x | P,#text
svg #3: <td>c</td> | td{svg}
svg #4: <tr><td>c</td></tr> | tr{svg}
svg #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
svg #6: <col></col> | col{svg}
svg #7: z | #text
svg #8: <b>1</b><p><b>2</b>3</p> | B,P
svg #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{svg}
svg #10: <circle r="1"></circle><b>t</b> | circle{svg},B
svg #11: <html a="1"></html>t | html{svg},#text
svg #12: <title>t</title> | title{svg}
svg #13: <a>1<a>2</a></a> | a{svg}
svg #14:  lead  | #text
svg #15: <!-- c --> | #comment
svg #16: &amp;&lt;A | #text
svg #17: <input type="hidden"><input></input></input> | input{svg}
svg #18: <p></p>t<table></table> | P,#text,TABLE
svg #19: <keygen>k</keygen> | keygen{svg}
math #0: x | #text
math #1: <br><p>a<b>c</b></p> | BR,P
math #2: <p></p>x | P,#text
math #3: <td>c</td> | td{MathML}
math #4: <tr><td>c</td></tr> | tr{MathML}
math #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
math #6: <col></col> | col{MathML}
math #7: z | #text
math #8: <b>1</b><p><b>2</b>3</p> | B,P
math #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{MathML},math{MathML}
math #10: <circle r="1"></circle><b>t</b> | circle{MathML},B
math #11: <html a="1"></html>t | html{MathML},#text
math #12: <title>t</title> | title{MathML}
math #13: <a>1<a>2</a></a> | a{MathML}
math #14:  lead  | #text
math #15: <!-- c --> | #comment
math #16: &amp;&lt;A | #text
math #17: <input type="hidden"><input></input></input> | input{MathML}
math #18: <p></p>t<table></table> | P,#text,TABLE
math #19: <keygen>k</keygen> | keygen{MathML}
foreignObject #0: x | #text
foreignObject #1: <br><p>a<b>c</b></p> | BR,P
foreignObject #2: <p></p>x | P,#text
foreignObject #3: c | #text
foreignObject #4: c | #text
foreignObject #5: abd<table><tbody><tr><td>c</td></tr></tbody></table>e | #text,TABLE,#text
foreignObject #6:  | 
foreignObject #7: z | #text
foreignObject #8: <b>1</b><p><b>2</b>3</p> | B,P
foreignObject #9: <svg><circle></circle></svg><math><mi>x</mi></math> | svg{svg},math{MathML}
foreignObject #10: <circle r="1"><b>t</b></circle> | CIRCLE
foreignObject #11: t | #text
foreignObject #12: <title>t</title> | TITLE
foreignObject #13: <a>1</a><a>2</a> | A,A
foreignObject #14:  lead  | #text
foreignObject #15: <!-- c --> | #comment
foreignObject #16: &amp;&lt;A | #text
foreignObject #17: <input type="hidden"><input> | INPUT,INPUT
foreignObject #18: <p></p>t<table></table> | P,#text,TABLE
foreignObject #19: <keygen>k | KEYGEN,#text
## writers
outer: <div id="a"><i id="new">n</i><br>tail</div>
parsed id: I
fragment parent: #text,LI
empty: []
XML document: XML fragment is not well-formed
built empty: <p>a</p><table></table>
