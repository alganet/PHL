--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A selector's namespace prefix is read as lexbor reads it with no @namespace
--DESCRIPTION--
querySelector() has no @namespace to bind a prefix, and php's lexbor then
ignores a type selector's: `svg|rect`, `foo|rect`, `|c` and `*|c` are the type
in any namespace, `ns|*` and `*|*` any element, and a `|name` may follow
another simple selector as one more type. An attribute's prefix is read and
never matches (`[xlink|href]`), and `[*|k]` is refused at its `*`. Here
`ns|name` matched nothing, `ns|*` was refused, and `[*|k]` matched.
--FILE--
<?php
$h = Dom\HTMLDocument::createFromString('<p xml:lang=en>x</p><svg><rect xlink:href=a /><g/></svg><math><mi/></math>', LIBXML_NOERROR);
$x = Dom\XMLDocument::createFromString('<r xmlns:a="urn:a" xmlns:svg="urn:s"><a:c a:k="1" k="2"/><svg:rect/><c/></r>');
function t($d, $s, $l) { try { $r = $d->querySelectorAll($s); $t = []; foreach ($r as $e) $t[] = ($e->prefix ? $e->prefix . ':' : '') . $e->localName; echo "$l $s: ", implode(',', $t), "\n"; } catch (Throwable $e) { echo "$l $s: ", $e->getMessage(), "\n"; } }
foreach (['svg|rect', 'svg|*', 'html|p', 'math|mi', 'foo|rect', 'a|c', '*|c', '*|rect', '|c', '|rect', '|p', 'svg|g', 'a|*', 'xlink|rect', '[xlink|href]', '[*|href]', '[|k]', '[a|k]', '[svg|k]', '[xml|lang]', '[*|lang]', 'svg|RECT', 'SVG|rect', 'ns|c'] as $s) {
  t($h, $s, 'H'); t($x, $s, 'X');
}
function t2($d, $s) { try { $r = $d->querySelectorAll($s); echo "$s: ", count($r), "\n"; } catch (Throwable $e) { echo "$s: ", $e->getMessage(), "\n"; } }
foreach (['[a|k=1]', '[a|k="1"]', '[a|k', '[a|k=', '[|k=2]', '[lang|=en]', '[lang|=en i]', '[a|*]', '[a|]', '[|]', '[a||k]', '[*|k=2]', '[* |k]', '[a |k]', '[a| k]', 'a |c', 'a| c', 'a|', '|', '*|', '*|*', 'a|c|d', 'c|', '[k|=2]', '[a|k|=1]', '[a|k^=1]', 'svg|rect.x', 'svg|rect:first-child', 'a|c > c', '.x|c', '#i|c', '*|*:root'] as $s) t2($x, $s);

--EXPECT--
H svg|rect: rect
X svg|rect: svg:rect
H svg|*: html,head,body,p,svg,rect,g,math,mi
X svg|*: r,a:c,svg:rect,c
H html|p: p
X html|p: 
H math|mi: mi
X math|mi: 
H foo|rect: rect
X foo|rect: svg:rect
H a|c: 
X a|c: a:c,c
H *|c: 
X *|c: a:c,c
H *|rect: rect
X *|rect: svg:rect
H |c: 
X |c: a:c,c
H |rect: rect
X |rect: svg:rect
H |p: p
X |p: 
H svg|g: g
X svg|g: 
H a|*: html,head,body,p,svg,rect,g,math,mi
X a|*: r,a:c,svg:rect,c
H xlink|rect: rect
X xlink|rect: svg:rect
H [xlink|href]: 
X [xlink|href]: 
H [*|href]: Invalid selector (Selectors. Unexpected token: *)
X [*|href]: Invalid selector (Selectors. Unexpected token: *)
H [|k]: 
X [|k]: 
H [a|k]: 
X [a|k]: 
H [svg|k]: 
X [svg|k]: 
H [xml|lang]: 
X [xml|lang]: 
H [*|lang]: Invalid selector (Selectors. Unexpected token: *)
X [*|lang]: Invalid selector (Selectors. Unexpected token: *)
H svg|RECT: 
X svg|RECT: 
H SVG|rect: rect
X SVG|rect: svg:rect
H ns|c: 
X ns|c: a:c,c
[a|k=1]: Invalid selector (Selectors. Unexpected token: 1)
[a|k="1"]: 0
[a|k: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
[a|k=: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
[|k=2]: Invalid selector (Selectors. Unexpected token: 2)
[lang|=en]: 0
[lang|=en i]: 0
[a|*]: Invalid selector (Selectors. Unexpected token: *)
[a|]: Invalid selector (Selectors. Unexpected token: ])
[|]: Invalid selector (Selectors. Unexpected token: ])
[a||k]: Invalid selector (Selectors. Unexpected token: |)
[*|k=2]: Invalid selector (Selectors. Unexpected token: *)
[* |k]: Invalid selector (Selectors. Unexpected token: *)
[a |k]: Invalid selector (Selectors. Unexpected token: k)
[a| k]: Invalid selector (Selectors. Unexpected token:  )
a |c: 0
a| c: Invalid selector (Selectors. Unexpected token:  )
a|: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
|: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
*|: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
*|*: 4
a|c|d: 0
c|: Invalid selector (Selectors. Unexpected token: END-OF-FILE)
[k|=2]: Invalid selector (Selectors. Unexpected token: 2)
[a|k|=1]: Invalid selector (Selectors. Unexpected token: 1)
[a|k^=1]: Invalid selector (Selectors. Unexpected token: 1)
svg|rect.x: 0
svg|rect:first-child: 0
a|c > c: 0
.x|c: 0
#i|c: 0
*|*:root: 1
