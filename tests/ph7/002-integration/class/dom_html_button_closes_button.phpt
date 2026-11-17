--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: a <button> start tag closes a button already in scope
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
foreach (['<button><button>', '<button>a<b>x<button>y</button>z', '<button><div>d<button>e', '<button><table><td><button>q</table>w',
  '<p><button>a<p>b<button>c', '<button><svg><button>s</svg>t', '<button>1</button><button>2', '<select><button>o<button>p</select>',
  '<button><template><button>t</template>u', '<button><a>a<button>b', '<button><marquee><button>m'] as $s) {
  foreach (['', '<!DOCTYPE html>'] as $dt) {
    $d = Dom\HTMLDocument::createFromString($dt . $s, LIBXML_NOERROR);
    echo ($dt ? 'S ' : 'Q '), $s, " => ", $d->body->innerHTML, "\n";
  }
  $d = Dom\HTMLDocument::createFromString('<!DOCTYPE html><div></div>', LIBXML_NOERROR);
  $d->body->firstChild->innerHTML = $s;
  echo "F ", $s, " => ", $d->body->firstChild->innerHTML, "\n";
}
--EXPECT--
Q <button><button> => <button></button><button></button>
S <button><button> => <button></button><button></button>
F <button><button> => <button></button><button></button>
Q <button>a<b>x<button>y</button>z => <button>a<b>x</b></button><b><button>y</button>z</b>
S <button>a<b>x<button>y</button>z => <button>a<b>x</b></button><b><button>y</button>z</b>
F <button>a<b>x<button>y</button>z => <button>a<b>x</b></button><b><button>y</button>z</b>
Q <button><div>d<button>e => <button><div>d</div></button><button>e</button>
S <button><div>d<button>e => <button><div>d</div></button><button>e</button>
F <button><div>d<button>e => <button><div>d</div></button><button>e</button>
Q <button><table><td><button>q</table>w => <button><table><tbody><tr><td><button>q</button></td></tr></tbody></table>w</button>
S <button><table><td><button>q</table>w => <button><table><tbody><tr><td><button>q</button></td></tr></tbody></table>w</button>
F <button><table><td><button>q</table>w => <button><table><tbody><tr><td><button>q</button></td></tr></tbody></table>w</button>
Q <p><button>a<p>b<button>c => <p><button>a<p>b</p></button><button>c</button></p>
S <p><button>a<p>b<button>c => <p><button>a<p>b</p></button><button>c</button></p>
F <p><button>a<p>b<button>c => <p><button>a<p>b</p></button><button>c</button></p>
Q <button><svg><button>s</svg>t => <button><svg><button>s</button></svg>t</button>
S <button><svg><button>s</svg>t => <button><svg><button>s</button></svg>t</button>
F <button><svg><button>s</svg>t => <button><svg><button>s</button></svg>t</button>
Q <button>1</button><button>2 => <button>1</button><button>2</button>
S <button>1</button><button>2 => <button>1</button><button>2</button>
F <button>1</button><button>2 => <button>1</button><button>2</button>
Q <select><button>o<button>p</select> => <select><button>o</button><button>p</button></select>
S <select><button>o<button>p</select> => <select><button>o</button><button>p</button></select>
F <select><button>o<button>p</select> => <select><button>o</button><button>p</button></select>
Q <button><template><button>t</template>u => <button><template><button>t</button></template>u</button>
S <button><template><button>t</template>u => <button><template><button>t</button></template>u</button>
F <button><template><button>t</template>u => <button><template><button>t</button></template>u</button>
Q <button><a>a<button>b => <button><a>a</a></button><a><button>b</button></a>
S <button><a>a<button>b => <button><a>a</a></button><a><button>b</button></a>
F <button><a>a<button>b => <button><a>a</a></button><a><button>b</button></a>
Q <button><marquee><button>m => <button><marquee><button>m</button></marquee></button>
S <button><marquee><button>m => <button><marquee><button>m</button></marquee></button>
F <button><marquee><button>m => <button><marquee><button>m</button></marquee></button>
