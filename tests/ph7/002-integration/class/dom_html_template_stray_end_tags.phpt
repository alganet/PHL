--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: text in a template borrows the body rules without leaving the template mode, so a stray end tag is dropped
--SKIPIF--
<?php
if (!class_exists('Dom\HTMLDocument')) {
    die("skip this build has no Dom\\HTMLDocument\n");
}
--FILE--
<?php
foreach (['<template>y</p>z', '<template>y</div>z</template>w', '<template><!--c--></p>q</template>', '<template>a</br>b</template>',
  '<template> </p>x</template>', '<template><b>y</b></p>z</template>', '<template>y<div></p>z</div></template>', '<template>y</template>z</p>',
  '<template>y</table>z</template>', '<template>y</option>z</template>', '<div>x<template>y</p>z', '<template>t<template>u</p>v</template></p>w</template>',
  '<template>y</body>z</template>', '<template>y</html>z</template>', '<table><template>y</p>z</template></table>'] as $s) {
  foreach (['', '<!DOCTYPE html>'] as $dt) {
    $d = Dom\HTMLDocument::createFromString($dt . $s, LIBXML_NOERROR);
    echo ($dt ? 'S ' : 'Q '), $s, " => ", $d->saveHtml($d->body), "\n";
  }
  $d = Dom\HTMLDocument::createFromString('<!DOCTYPE html><div></div>', LIBXML_NOERROR);
  $d->body->firstChild->innerHTML = $s;
  echo "F ", $s, " => ", $d->body->firstChild->innerHTML, "\n";
}
--EXPECT--
Q <template>y</p>z => <body></body>
S <template>y</p>z => <body></body>
F <template>y</p>z => <template>yz</template>
Q <template>y</div>z</template>w => <body>w</body>
S <template>y</div>z</template>w => <body>w</body>
F <template>y</div>z</template>w => <template>yz</template>w
Q <template><!--c--></p>q</template> => <body></body>
S <template><!--c--></p>q</template> => <body></body>
F <template><!--c--></p>q</template> => <template><!--c-->q</template>
Q <template>a</br>b</template> => <body></body>
S <template>a</br>b</template> => <body></body>
F <template>a</br>b</template> => <template>ab</template>
Q <template> </p>x</template> => <body></body>
S <template> </p>x</template> => <body></body>
F <template> </p>x</template> => <template> x</template>
Q <template><b>y</b></p>z</template> => <body></body>
S <template><b>y</b></p>z</template> => <body></body>
F <template><b>y</b></p>z</template> => <template><b>y</b><p></p>z</template>
Q <template>y<div></p>z</div></template> => <body></body>
S <template>y<div></p>z</div></template> => <body></body>
F <template>y<div></p>z</div></template> => <template>y<div><p></p>z</div></template>
Q <template>y</template>z</p> => <body>z<p></p></body>
S <template>y</template>z</p> => <body>z<p></p></body>
F <template>y</template>z</p> => <template>y</template>z<p></p>
Q <template>y</table>z</template> => <body></body>
S <template>y</table>z</template> => <body></body>
F <template>y</table>z</template> => <template>yz</template>
Q <template>y</option>z</template> => <body></body>
S <template>y</option>z</template> => <body></body>
F <template>y</option>z</template> => <template>yz</template>
Q <div>x<template>y</p>z => <body><div>x<template>yz</template></div></body>
S <div>x<template>y</p>z => <body><div>x<template>yz</template></div></body>
F <div>x<template>y</p>z => <div>x<template>yz</template></div>
Q <template>t<template>u</p>v</template></p>w</template> => <body></body>
S <template>t<template>u</p>v</template></p>w</template> => <body></body>
F <template>t<template>u</p>v</template></p>w</template> => <template>t<template>uv</template>w</template>
Q <template>y</body>z</template> => <body></body>
S <template>y</body>z</template> => <body></body>
F <template>y</body>z</template> => <template>yz</template>
Q <template>y</html>z</template> => <body></body>
S <template>y</html>z</template> => <body></body>
F <template>y</html>z</template> => <template>yz</template>
Q <table><template>y</p>z</template></table> => <body><table><template>yz</template></table></body>
S <table><template>y</p>z</template></table> => <body><table><template>yz</template></table></body>
F <table><template>y</p>z</template></table> => <table><template>yz</template></table>
