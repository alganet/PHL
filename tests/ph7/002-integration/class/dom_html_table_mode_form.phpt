--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: a <form> in table mode -- also under content fostered out of the table -- is inserted where it stands and popped at once
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
foreach (['<table>x<div>y<form>z', '<table>x<p>y<form>z', '<table>x<select>y<form>z', '<table>x<b>y<form>z</b>w',
  '<table><form>f<tr><td>c</td></tr></table>', '<table><tbody><form>g</tbody></table>', '<table><tr><form>h<td>c</table>',
  '<table><td><form>in cell</form></td></table>', '<table><caption><form>cap</caption></table>', '<template><table><form>t</table></template>',
  '<table><template><form>u</template></table>', '<form>o<table><div><form>i</table>', '<table>x<div><form>a</div><form>b',
  '<table><colgroup><form>c</table>', '<table>x<div>y<form></form>z</div></table>', '<table>x<p><form>q</table>r'] as $s) {
  foreach (['', '<!DOCTYPE html>'] as $dt) {
    $d = Dom\HTMLDocument::createFromString($dt . $s, LIBXML_NOERROR);
    echo ($dt ? 'S ' : 'Q '), $s, " => ", $d->saveHtml($d->body), "\n";
  }
  $d = Dom\HTMLDocument::createFromString('<!DOCTYPE html><div></div>', LIBXML_NOERROR);
  $d->body->firstChild->innerHTML = $s;
  echo "F ", $s, " => ", $d->body->firstChild->innerHTML, "\n";
}
--EXPECT--
Q <table>x<div>y<form>z => <body>x<div>y<form></form>z</div><table></table></body>
S <table>x<div>y<form>z => <body>x<div>y<form></form>z</div><table></table></body>
F <table>x<div>y<form>z => x<div>y<form></form>z</div><table></table>
Q <table>x<p>y<form>z => <body>x<p>y<form></form>z</p><table></table></body>
S <table>x<p>y<form>z => <body>x<p>y<form></form>z</p><table></table></body>
F <table>x<p>y<form>z => x<p>y<form></form>z</p><table></table>
Q <table>x<select>y<form>z => <body>x<select>y<form></form>z</select><table></table></body>
S <table>x<select>y<form>z => <body>x<select>y<form></form>z</select><table></table></body>
F <table>x<select>y<form>z => x<select>y<form></form>z</select><table></table>
Q <table>x<b>y<form>z</b>w => <body>x<b>y<form></form>z</b>w<table></table></body>
S <table>x<b>y<form>z</b>w => <body>x<b>y<form></form>z</b>w<table></table></body>
F <table>x<b>y<form>z</b>w => x<b>y<form></form>z</b>w<table></table>
Q <table><form>f<tr><td>c</td></tr></table> => <body>f<table><form></form><tbody><tr><td>c</td></tr></tbody></table></body>
S <table><form>f<tr><td>c</td></tr></table> => <body>f<table><form></form><tbody><tr><td>c</td></tr></tbody></table></body>
F <table><form>f<tr><td>c</td></tr></table> => f<table><form></form><tbody><tr><td>c</td></tr></tbody></table>
Q <table><tbody><form>g</tbody></table> => <body>g<table><tbody><form></form></tbody></table></body>
S <table><tbody><form>g</tbody></table> => <body>g<table><tbody><form></form></tbody></table></body>
F <table><tbody><form>g</tbody></table> => g<table><tbody><form></form></tbody></table>
Q <table><tr><form>h<td>c</table> => <body>h<table><tbody><tr><form></form><td>c</td></tr></tbody></table></body>
S <table><tr><form>h<td>c</table> => <body>h<table><tbody><tr><form></form><td>c</td></tr></tbody></table></body>
F <table><tr><form>h<td>c</table> => h<table><tbody><tr><form></form><td>c</td></tr></tbody></table>
Q <table><td><form>in cell</form></td></table> => <body><table><tbody><tr><td><form>in cell</form></td></tr></tbody></table></body>
S <table><td><form>in cell</form></td></table> => <body><table><tbody><tr><td><form>in cell</form></td></tr></tbody></table></body>
F <table><td><form>in cell</form></td></table> => <table><tbody><tr><td><form>in cell</form></td></tr></tbody></table>
Q <table><caption><form>cap</caption></table> => <body><table><caption><form>cap</form></caption></table></body>
S <table><caption><form>cap</caption></table> => <body><table><caption><form>cap</form></caption></table></body>
F <table><caption><form>cap</caption></table> => <table><caption><form>cap</form></caption></table>
Q <template><table><form>t</table></template> => <body></body>
S <template><table><form>t</table></template> => <body></body>
F <template><table><form>t</table></template> => <template>t<table></table></template>
Q <table><template><form>u</template></table> => <body><table><template><form>u</form></template></table></body>
S <table><template><form>u</template></table> => <body><table><template><form>u</form></template></table></body>
F <table><template><form>u</template></table> => <table><template><form>u</form></template></table>
Q <form>o<table><div><form>i</table> => <body><form>o<div>i</div><table></table></form></body>
S <form>o<table><div><form>i</table> => <body><form>o<div>i</div><table></table></form></body>
F <form>o<table><div><form>i</table> => <form>o<div>i</div><table></table></form>
Q <table>x<div><form>a</div><form>b => <body>x<div><form></form>a</div>b<table></table></body>
S <table>x<div><form>a</div><form>b => <body>x<div><form></form>a</div>b<table></table></body>
F <table>x<div><form>a</div><form>b => x<div><form></form>a</div>b<table></table>
Q <table><colgroup><form>c</table> => <body>c<table><colgroup></colgroup><form></form></table></body>
S <table><colgroup><form>c</table> => <body>c<table><colgroup></colgroup><form></form></table></body>
F <table><colgroup><form>c</table> => c<table><colgroup></colgroup><form></form></table>
Q <table>x<div>y<form></form>z</div></table> => <body>x<div>y<form></form>z</div><table></table></body>
S <table>x<div>y<form></form>z</div></table> => <body>x<div>y<form></form>z</div><table></table></body>
F <table>x<div>y<form></form>z</div></table> => x<div>y<form></form>z</div><table></table>
Q <table>x<p><form>q</table>r => <body>x<p><form></form>q</p><table></table>r</body>
S <table>x<p><form>q</table>r => <body>x<p><form></form>q</p><table></table>r</body>
F <table>x<p><form>q</table>r => x<p><form></form>q</p><table></table>r
