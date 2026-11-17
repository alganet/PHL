--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: the form element pointer -- a second <form> is dropped and </form> closes the form it names
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
foreach (['<form><form>f', '<form>a</form><form>b', '<form><div>x</form>y', '<form><p>x</form>y', '<div><form></div>z</form>w',
  '<form><table><form>t</table>', '<table><form><tr><td>c</td></tr></form>x</table>', '<table><form></table><form>q',
  '</form>stray', '<form><template><form>in</form></template>o</form>', '<template><form><form>t</template>',
  '<form><li>i</form>after', '<form><select><option>o</form>s', '<form><b>b</form>c', '<form><svg></form></svg>v',
  '<form id="a"><input></form><form id="b"><input></form>'] as $s) {
  foreach (['', '<!DOCTYPE html>'] as $dt) {
    $d = Dom\HTMLDocument::createFromString($dt . $s, LIBXML_NOERROR);
    echo ($dt ? 'S ' : 'Q '), $s, " => ", $d->body->innerHTML, "\n";
  }
  $d = Dom\HTMLDocument::createFromString('<!DOCTYPE html><div></div>', LIBXML_NOERROR);
  $d->body->firstChild->innerHTML = $s;
  echo "F ", $s, " => ", $d->body->firstChild->innerHTML, "\n";
}
$d = Dom\HTMLDocument::createFromString('<!DOCTYPE html><form id="ctx"></form>', LIBXML_NOERROR);
$form = $d->getElementById('ctx');
foreach (['<form><form>f', '<input></form><form>g', '<div><form>h</div>'] as $s) {
    $form->innerHTML = $s;
    echo "form context: ", $s, " => ", $form->innerHTML, "\n";
}
--EXPECT--
Q <form><form>f => <form>f</form>
S <form><form>f => <form>f</form>
F <form><form>f => <form>f</form>
Q <form>a</form><form>b => <form>a</form><form>b</form>
S <form>a</form><form>b => <form>a</form><form>b</form>
F <form>a</form><form>b => <form>a</form><form>b</form>
Q <form><div>x</form>y => <form><div>xy</div></form>
S <form><div>x</form>y => <form><div>xy</div></form>
F <form><div>x</form>y => <form><div>xy</div></form>
Q <form><p>x</form>y => <form><p>x</p></form>y
S <form><p>x</form>y => <form><p>x</p></form>y
F <form><p>x</form>y => <form><p>x</p></form>y
Q <div><form></div>z</form>w => <div><form></form></div>zw
S <div><form></div>z</form>w => <div><form></form></div>zw
F <div><form></div>z</form>w => <div><form></form></div>zw
Q <form><table><form>t</table> => <form>t<table></table></form>
S <form><table><form>t</table> => <form>t<table></table></form>
F <form><table><form>t</table> => <form>t<table></table></form>
Q <table><form><tr><td>c</td></tr></form>x</table> => x<table><form></form><tbody><tr><td>c</td></tr></tbody></table>
S <table><form><tr><td>c</td></tr></form>x</table> => x<table><form></form><tbody><tr><td>c</td></tr></tbody></table>
F <table><form><tr><td>c</td></tr></form>x</table> => x<table><form></form><tbody><tr><td>c</td></tr></tbody></table>
Q <table><form></table><form>q => <table><form></form></table>q
S <table><form></table><form>q => <table><form></form></table>q
F <table><form></table><form>q => <table><form></form></table>q
Q </form>stray => stray
S </form>stray => stray
F </form>stray => stray
Q <form><template><form>in</form></template>o</form> => <form><template><form>in</form></template>o</form>
S <form><template><form>in</form></template>o</form> => <form><template><form>in</form></template>o</form>
F <form><template><form>in</form></template>o</form> => <form><template><form>in</form></template>o</form>
Q <template><form><form>t</template> => 
S <template><form><form>t</template> => 
F <template><form><form>t</template> => <template><form><form>t</form></form></template>
Q <form><li>i</form>after => <form><li>i</li></form>after
S <form><li>i</form>after => <form><li>i</li></form>after
F <form><li>i</form>after => <form><li>i</li></form>after
Q <form><select><option>o</form>s => <form><select><option>os</option></select></form>
S <form><select><option>o</form>s => <form><select><option>os</option></select></form>
F <form><select><option>o</form>s => <form><select><option>os</option></select></form>
Q <form><b>b</form>c => <form><b>bc</b></form>
S <form><b>b</form>c => <form><b>bc</b></form>
F <form><b>b</form>c => <form><b>bc</b></form>
Q <form><svg></form></svg>v => <form><svg></svg></form>v
S <form><svg></form></svg>v => <form><svg></svg></form>v
F <form><svg></form></svg>v => <form><svg></svg></form>v
Q <form id="a"><input></form><form id="b"><input></form> => <form id="a"><input></form><form id="b"><input></form>
S <form id="a"><input></form><form id="b"><input></form> => <form id="a"><input></form><form id="b"><input></form>
F <form id="a"><input></form><form id="b"><input></form> => <form id="a"><input></form><form id="b"><input></form>
form context: <form><form>f => f
form context: <input></form><form>g => <input><form>g</form>
form context: <div><form>h</div> => <div>h</div>
