--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: a select's content is parsed by the body rules (php's parser follows the 2025 spec), and end tags respect scope
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
$s = ['<select><b>1<p>2</b>3</select>', '<select><li>a<li>b</select>', '<select><input type=hidden><input></select>x',
 '<select><p><table>t</select>', '<select><option>a<option>b</select>', '<select><optgroup><option>a<optgroup>b</select>',
 '<select><option>a<hr>b</select>', '<select><option><optgroup>g</select>', '<select>x<select>y</select>z', '<select><div>d</div></select>',
 '<p><select><option>o<p>q</select>r', '<select><option><b>b</option>c</select>', '<select><textarea>t</textarea></select>',
 '<select><keygen>k</select>', '<select><svg><circle/></svg></select>', '<select><table><tr><td>c</table></select>', '<option>a<option>b',
 '<optgroup>a<option>b<optgroup>c', '<select><option>a</select><option>b', '<div><select></div>x</select>y', '<select><button>b</button><option>o</select>',
 '<select><template><option>t</template></select>', '<select><option>a</option></option>b</select>', '<select><optgroup>a</optgroup></optgroup>b</select>',
 '<table><select><option>a<td>b</select>', '<select><a>1<a>2</select>', '<select><img><br></select>', '<hr><option>a<hr>',
 '<table>x<select>y<table>z', '<select>x<form>y</form>z', '<form>x<template>y</form>z', '<table>x<td>y<table>z',
 '<option>x<div>y</option>z', '<option>x<table>y</option>z', '<span>x<div>y</span>z', '<div>x<section>y</div>z'];
foreach ($s as $x) {
  foreach (['', '<!DOCTYPE html>'] as $dt) {
    $d = Dom\HTMLDocument::createFromString($dt . $x, LIBXML_NOERROR);
    echo ($dt ? 'S ' : 'Q '), $x, " => ", $d->body->innerHTML, "\n";
  }
  foreach (['div', 'select'] as $c) {
    $d = Dom\HTMLDocument::createFromString('<!DOCTYPE html><p>q</p>', LIBXML_NOERROR);
    $e = $d->createElement($c); $d->body->append($e); $e->innerHTML = $x;
    echo "F$c ", $x, " => ", $e->innerHTML, "\n";
  }
}
--EXPECT--
Q <select><b>1<p>2</b>3</select> => <select><b>1</b><p><b>2</b>3</p></select>
S <select><b>1<p>2</b>3</select> => <select><b>1</b><p><b>2</b>3</p></select>
Fdiv <select><b>1<p>2</b>3</select> => <select><b>1</b><p><b>2</b>3</p></select>
Fselect <select><b>1<p>2</b>3</select> => <b>1</b><p><b>2</b>3</p>
Q <select><li>a<li>b</select> => <select><li>a</li><li>b</li></select>
S <select><li>a<li>b</select> => <select><li>a</li><li>b</li></select>
Fdiv <select><li>a<li>b</select> => <select><li>a</li><li>b</li></select>
Fselect <select><li>a<li>b</select> => <li>a</li><li>b</li>
Q <select><input type=hidden><input></select>x => <select></select><input type="hidden"><input>x
S <select><input type=hidden><input></select>x => <select></select><input type="hidden"><input>x
Fdiv <select><input type=hidden><input></select>x => <select></select><input type="hidden"><input>x
Fselect <select><input type=hidden><input></select>x => x
Q <select><p><table>t</select> => <select><p>t<table></table></p></select>
S <select><p><table>t</select> => <select><p></p>t<table></table></select>
Fdiv <select><p><table>t</select> => <select><p></p>t<table></table></select>
Fselect <select><p><table>t</select> => <p></p>t<table></table>
Q <select><option>a<option>b</select> => <select><option>a</option><option>b</option></select>
S <select><option>a<option>b</select> => <select><option>a</option><option>b</option></select>
Fdiv <select><option>a<option>b</select> => <select><option>a</option><option>b</option></select>
Fselect <select><option>a<option>b</select> => <option>a</option><option>b</option>
Q <select><optgroup><option>a<optgroup>b</select> => <select><optgroup><option>a</option></optgroup><optgroup>b</optgroup></select>
S <select><optgroup><option>a<optgroup>b</select> => <select><optgroup><option>a</option></optgroup><optgroup>b</optgroup></select>
Fdiv <select><optgroup><option>a<optgroup>b</select> => <select><optgroup><option>a</option></optgroup><optgroup>b</optgroup></select>
Fselect <select><optgroup><option>a<optgroup>b</select> => <optgroup><option>a</option><optgroup>b</optgroup></optgroup>
Q <select><option>a<hr>b</select> => <select><option>a</option><hr>b</select>
S <select><option>a<hr>b</select> => <select><option>a</option><hr>b</select>
Fdiv <select><option>a<hr>b</select> => <select><option>a</option><hr>b</select>
Fselect <select><option>a<hr>b</select> => <option>a<hr>b</option>
Q <select><option><optgroup>g</select> => <select><option></option><optgroup>g</optgroup></select>
S <select><option><optgroup>g</select> => <select><option></option><optgroup>g</optgroup></select>
Fdiv <select><option><optgroup>g</select> => <select><option></option><optgroup>g</optgroup></select>
Fselect <select><option><optgroup>g</select> => <option></option><optgroup>g</optgroup>
Q <select>x<select>y</select>z => <select>x</select>yz
S <select>x<select>y</select>z => <select>x</select>yz
Fdiv <select>x<select>y</select>z => <select>x</select>yz
Fselect <select>x<select>y</select>z => xyz
Q <select><div>d</div></select> => <select><div>d</div></select>
S <select><div>d</div></select> => <select><div>d</div></select>
Fdiv <select><div>d</div></select> => <select><div>d</div></select>
Fselect <select><div>d</div></select> => <div>d</div>
Q <p><select><option>o<p>q</select>r => <p><select><option>o<p>q</p></option></select>r</p>
S <p><select><option>o<p>q</select>r => <p><select><option>o<p>q</p></option></select>r</p>
Fdiv <p><select><option>o<p>q</select>r => <p><select><option>o<p>q</p></option></select>r</p>
Fselect <p><select><option>o<p>q</select>r => <p><option>o</option></p><p>qr</p>
Q <select><option><b>b</option>c</select> => <select><option><b>b</b></option><b>c</b></select>
S <select><option><b>b</option>c</select> => <select><option><b>b</b></option><b>c</b></select>
Fdiv <select><option><b>b</option>c</select> => <select><option><b>b</b></option><b>c</b></select>
Fselect <select><option><b>b</option>c</select> => <option><b>b</b></option><b>c</b>
Q <select><textarea>t</textarea></select> => <select><textarea>t</textarea></select>
S <select><textarea>t</textarea></select> => <select><textarea>t</textarea></select>
Fdiv <select><textarea>t</textarea></select> => <select><textarea>t</textarea></select>
Fselect <select><textarea>t</textarea></select> => <textarea>t</textarea>
Q <select><keygen>k</select> => <select><keygen>k</select>
S <select><keygen>k</select> => <select><keygen>k</select>
Fdiv <select><keygen>k</select> => <select><keygen>k</select>
Fselect <select><keygen>k</select> => <keygen>k
Q <select><svg><circle/></svg></select> => <select><svg><circle></circle></svg></select>
S <select><svg><circle/></svg></select> => <select><svg><circle></circle></svg></select>
Fdiv <select><svg><circle/></svg></select> => <select><svg><circle></circle></svg></select>
Fselect <select><svg><circle/></svg></select> => <svg><circle></circle></svg>
Q <select><table><tr><td>c</table></select> => <select><table><tbody><tr><td>c</td></tr></tbody></table></select>
S <select><table><tr><td>c</table></select> => <select><table><tbody><tr><td>c</td></tr></tbody></table></select>
Fdiv <select><table><tr><td>c</table></select> => <select><table><tbody><tr><td>c</td></tr></tbody></table></select>
Fselect <select><table><tr><td>c</table></select> => <table><tbody><tr><td>c</td></tr></tbody></table>
Q <option>a<option>b => <option>a</option><option>b</option>
S <option>a<option>b => <option>a</option><option>b</option>
Fdiv <option>a<option>b => <option>a</option><option>b</option>
Fselect <option>a<option>b => <option>a</option><option>b</option>
Q <optgroup>a<option>b<optgroup>c => <optgroup>a<option>b</option><optgroup>c</optgroup></optgroup>
S <optgroup>a<option>b<optgroup>c => <optgroup>a<option>b</option><optgroup>c</optgroup></optgroup>
Fdiv <optgroup>a<option>b<optgroup>c => <optgroup>a<option>b</option><optgroup>c</optgroup></optgroup>
Fselect <optgroup>a<option>b<optgroup>c => <optgroup>a<option>b</option><optgroup>c</optgroup></optgroup>
Q <select><option>a</select><option>b => <select><option>a</option></select><option>b</option>
S <select><option>a</select><option>b => <select><option>a</option></select><option>b</option>
Fdiv <select><option>a</select><option>b => <select><option>a</option></select><option>b</option>
Fselect <select><option>a</select><option>b => <option>a</option><option>b</option>
Q <div><select></div>x</select>y => <div><select>x</select>y</div>
S <div><select></div>x</select>y => <div><select>x</select>y</div>
Fdiv <div><select></div>x</select>y => <div><select>x</select>y</div>
Fselect <div><select></div>x</select>y => <div></div>xy
Q <select><button>b</button><option>o</select> => <select><button>b</button><option>o</option></select>
S <select><button>b</button><option>o</select> => <select><button>b</button><option>o</option></select>
Fdiv <select><button>b</button><option>o</select> => <select><button>b</button><option>o</option></select>
Fselect <select><button>b</button><option>o</select> => <button>b</button><option>o</option>
Q <select><template><option>t</template></select> => <select><template><option>t</option></template></select>
S <select><template><option>t</template></select> => <select><template><option>t</option></template></select>
Fdiv <select><template><option>t</template></select> => <select><template><option>t</option></template></select>
Fselect <select><template><option>t</template></select> => <template><option>t</option></template>
Q <select><option>a</option></option>b</select> => <select><option>a</option>b</select>
S <select><option>a</option></option>b</select> => <select><option>a</option>b</select>
Fdiv <select><option>a</option></option>b</select> => <select><option>a</option>b</select>
Fselect <select><option>a</option></option>b</select> => <option>a</option>b
Q <select><optgroup>a</optgroup></optgroup>b</select> => <select><optgroup>a</optgroup>b</select>
S <select><optgroup>a</optgroup></optgroup>b</select> => <select><optgroup>a</optgroup>b</select>
Fdiv <select><optgroup>a</optgroup></optgroup>b</select> => <select><optgroup>a</optgroup>b</select>
Fselect <select><optgroup>a</optgroup></optgroup>b</select> => <optgroup>a</optgroup>b
Q <table><select><option>a<td>b</select> => <select><option>a</option></select><table><tbody><tr><td>b</td></tr></tbody></table>
S <table><select><option>a<td>b</select> => <select><option>a</option></select><table><tbody><tr><td>b</td></tr></tbody></table>
Fdiv <table><select><option>a<td>b</select> => <select><option>a</option></select><table><tbody><tr><td>b</td></tr></tbody></table>
Fselect <table><select><option>a<td>b</select> => <option>a</option><table><tbody><tr><td>b</td></tr></tbody></table>
Q <select><a>1<a>2</select> => <select><a>1</a><a>2</a></select>
S <select><a>1<a>2</select> => <select><a>1</a><a>2</a></select>
Fdiv <select><a>1<a>2</select> => <select><a>1</a><a>2</a></select>
Fselect <select><a>1<a>2</select> => <a>1</a><a>2</a>
Q <select><img><br></select> => <select><img><br></select>
S <select><img><br></select> => <select><img><br></select>
Fdiv <select><img><br></select> => <select><img><br></select>
Fselect <select><img><br></select> => <img><br>
Q <hr><option>a<hr> => <hr><option>a<hr></option>
S <hr><option>a<hr> => <hr><option>a<hr></option>
Fdiv <hr><option>a<hr> => <hr><option>a<hr></option>
Fselect <hr><option>a<hr> => <hr><option>a<hr></option>
Q <table>x<select>y<table>z => x<select>y</select><table></table>z<table></table>
S <table>x<select>y<table>z => x<select>y</select><table></table>z<table></table>
Fdiv <table>x<select>y<table>z => x<select>y</select><table></table>z<table></table>
Fselect <table>x<select>y<table>z => xy<table></table>z<table></table>
Q <select>x<form>y</form>z => <select>x<form>y</form>z</select>
S <select>x<form>y</form>z => <select>x<form>y</form>z</select>
Fdiv <select>x<form>y</form>z => <select>x<form>y</form>z</select>
Fselect <select>x<form>y</form>z => x<form>y</form>z
Q <form>x<template>y</form>z => <form>x<template>yz</template></form>
S <form>x<template>y</form>z => <form>x<template>yz</template></form>
Fdiv <form>x<template>y</form>z => <form>x<template>yz</template></form>
Fselect <form>x<template>y</form>z => <form>x<template>yz</template></form>
Q <table>x<td>y<table>z => x<table><tbody><tr><td>yz<table></table></td></tr></tbody></table>
S <table>x<td>y<table>z => x<table><tbody><tr><td>yz<table></table></td></tr></tbody></table>
Fdiv <table>x<td>y<table>z => x<table><tbody><tr><td>yz<table></table></td></tr></tbody></table>
Fselect <table>x<td>y<table>z => x<table><tbody><tr><td>yz<table></table></td></tr></tbody></table>
Q <option>x<div>y</option>z => <option>x<div>yz</div></option>
S <option>x<div>y</option>z => <option>x<div>yz</div></option>
Fdiv <option>x<div>y</option>z => <option>x<div>yz</div></option>
Fselect <option>x<div>y</option>z => <option>x<div>yz</div></option>
Q <option>x<table>y</option>z => <option>xyz<table></table></option>
S <option>x<table>y</option>z => <option>xyz<table></table></option>
Fdiv <option>x<table>y</option>z => <option>xyz<table></table></option>
Fselect <option>x<table>y</option>z => <option>xyz<table></table></option>
Q <span>x<div>y</span>z => <span>x<div>yz</div></span>
S <span>x<div>y</span>z => <span>x<div>yz</div></span>
Fdiv <span>x<div>y</span>z => <span>x<div>yz</div></span>
Fselect <span>x<div>y</span>z => <span>x<div>yz</div></span>
Q <div>x<section>y</div>z => <div>x<section>y</section></div>z
S <div>x<section>y</div>z => <div>x<section>y</section></div>z
Fdiv <div>x<section>y</div>z => <div>x<section>y</section></div>z
Fselect <div>x<section>y</div>z => <div>x<section>y</section></div>z
