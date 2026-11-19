--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
nodes the HTML5 parser builds answer getLineNo() as php's lexbor bridge records them: the token's zero-based line, 0 for implied and reconstructed elements, table text on the token that flushed it, lines past 65535 through libxml's big-line rule, and the same through innerHTML
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
echo "== ln2\n";
(function () {
foreach ([2, 65530, 65533, 65534, 65535, 65536] as $n) {
    $html = str_repeat("\n", $n) . "<!doctype html>\n<body>\n    <p>hello<b>x</b></p><!--c--><i></i>\n</body>";
    $dom = Dom\HTMLDocument::createFromString($html);
    $p = $dom->body->firstElementChild;
    echo $n, ': body=', $dom->body->getLineNo(), ' p=', $p->getLineNo(), ' text=', $p->firstChild->getLineNo(), ' b=', $p->lastChild->getLineNo(), ' comment=', $p->nextSibling->getLineNo(), ' i=', $p->nextSibling->nextSibling->getLineNo(), ' html=', $dom->documentElement->getLineNo(), ' head=', $dom->head->getLineNo(), "\n";
}
$d = Dom\HTMLDocument::createFromString("x\n<p>\ny</p>", LIBXML_NOERROR);
echo $d->documentElement->getLineNo(), ' ', $d->body->getLineNo(), ' ', $d->body->firstChild->getLineNo(), ' ', $d->body->lastChild->getLineNo(), ' ', $d->body->lastChild->firstChild->getLineNo(), "\n";
$t = Dom\HTMLDocument::createFromString("<table>\n<tr><td>a</td></tr>\n<b>q</b></table>", LIBXML_NOERROR);
foreach ($t->querySelectorAll('*') as $e) echo $e->nodeName, ':', $e->getLineNo(), ' ';
echo "\n";
})();
echo "== ln3\n";
(function () {
$docs = [
 "<!-- c0 -->\n<html>\n<head>\n<title>t\n</title>\n</head>\n<body>\n<p>a\n<b>b\n<i>c\n</p>\nd</i>\n</b>\n</body>\n</html>\n<!-- after -->",
 "<table>\n<tr>\n<td>1\n</td>\nfoster\n<td>2</td>\n</tr>\n</table>",
 "<svg>\n<g>\n<![CDATA[x\ny]]>\n<foreignObject>\n<p>\nq</p>\n</foreignObject>\n</g>\n</svg>\n<math>\n<mi>x</mi>\n</math>",
 "<template>\n<li>a\n<li>b\n</template>\n<ul>\n<li>c\n<li>d\n</ul>",
 "<a>1\n<p>2\n</a>3\n</p>",
 "<select>\n<option>a\n<option>b\n</select>\n<image src=x>\n<frameset>",
 "text\nmore\n<br>\n\n\n<hr>end",
 "<div>\n<p>x\n<div>y\n</div>",
];
foreach ($docs as $i => $src) {
    $d = Dom\HTMLDocument::createFromString($src, LIBXML_NOERROR);
    $out = [];
    $walk = function ($n, $depth) use (&$walk, &$out) {
        foreach ($n->childNodes as $c) {
            $name = $c instanceof Dom\Element ? $c->localName : ($c instanceof Dom\Text ? '#t' : ($c instanceof Dom\Comment ? '#c' : get_class($c)));
            $out[] = str_repeat('.', $depth) . $name . ':' . $c->getLineNo();
            $walk($c, $depth + 1);
        }
    };
    $walk($d, 0);
    echo $i, ' ', implode(' ', $out), "\n";
}
})();
echo "== ln5\n";
(function () {
$d = Dom\HTMLDocument::createFromString("<div id=t></div>", LIBXML_NOERROR);
$t = $d->getElementById("t");
$t->innerHTML = "<p>x\n<i>y</i>\n</p>\n<b>q</b>";
foreach ($t->getElementsByTagName("*") as $e) echo $e->localName, ":", $e->getLineNo(), " ";
echo "\n";
})();
--EXPECT--
== ln2
2: body=3 p=4 text=4 b=4 comment=4 i=4 html=0 head=0
65530: body=65531 p=65532 text=65532 b=65532 comment=65532 i=65532 html=0 head=0
65533: body=65534 p=65535 text=65535 b=65535 comment=65535 i=65535 html=0 head=0
65534: body=65535 p=65536 text=65536 b=65536 comment=65536 i=65536 html=0 head=0
65535: body=65536 p=65537 text=65537 b=65537 comment=65537 i=65537 html=0 head=0
65536: body=65537 p=65538 text=65538 b=65538 comment=65538 i=65538 html=0 head=0
0 0 0 1 1
HTML:0 HEAD:0 BODY:0 B:2 TABLE:0 TBODY:0 TR:1 TD:1 
== ln3
0 #c:0 html:1 .head:2 ..#t:2 ..title:3 ...#t:3 ..#t:4 .#t:5 .body:6 ..#t:6 ..p:7 ...#t:7 ...b:8 ....#t:8 ....i:9 .....#t:9 ..b:0 ...i:0 ....#t:10 ...#t:11 ..#t:12 #c:15
1 html:0 .head:0 .body:0 ..#t:5 ..table:0 ...#t:1 ...tbody:0 ....tr:1 .....#t:2 .....td:2 ......#t:2 .....td:5 ......#t:5 .....#t:6 ....#t:7
2 html:0 .head:0 .body:0 ..svg:0 ...#t:0 ...g:1 ....#t:1 ....foreignObject:4 .....#t:4 .....p:5 ......#t:5 .....#t:6 ....#t:7 ...#t:8 ..#t:9 ..math:10 ...#t:10 ...mi:11 ....#t:11 ...#t:11
3 html:0 .head:0 ..template:0 ..#t:3 .body:0 ..ul:4 ...#t:4 ...li:5 ....#t:5 ...li:6 ....#t:6
4 html:0 .head:0 .body:0 ..a:0 ...#t:0 ..p:1 ...a:0 ....#t:1 ...#t:2
5 html:0 .head:0 .body:0 ..select:0 ...#t:0 ...option:1 ....#t:1 ...option:2 ....#t:2 ..#t:3 ..img:4 ..#t:4
6 html:0 .head:0 .body:0 ..#t:0 ..br:2 ..#t:2 ..hr:5 ..#t:5
7 html:0 .head:0 .body:0 ..div:0 ...#t:0 ...p:1 ....#t:1 ...div:2 ....#t:2
== ln5
p:0 i:1 b:3 
