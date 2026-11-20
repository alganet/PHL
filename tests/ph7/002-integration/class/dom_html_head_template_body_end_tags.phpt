--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A head template keeps its content past </head>, and </body> or </html> with no body in scope is dropped
--FILE--
<?php
foreach (["<template><html a=b></head></p></style></div>", "<template><html a=b></head></noscript><noscript>", "<template><b></head>x", "<template><html a=b>x</head>y", "<template><html a=b></body>z", "<template><html a=b></html>z", "<template></head></p>"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><head>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
foreach (["<object></body>x", "<marquee></html>x", "<applet></body><p>", "<select></body>x", "<div></body>x", "<table><td></body>x", "<template><td></body>x", "<table><td></col>x", "<table><td></caption>x", "<table><td></html>x", "<object></head>x<applet></head>y"] as $s) {
  $errs = [];
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<template><html a=b><\/head><\/p><\/style><\/div>"
  <!DOCTYPE html><html><head><template><p></p></template></head><body></body></html>
  unexpected-token 33-36|unexpected-closed-token 44-47|unexpected-closed-token 51|unexpected-closed-token 55-59|unexpected-closed-token 63-65
"<template><html a=b><\/head><\/noscript><noscript>"
  <!DOCTYPE html><html><head><template><noscript></noscript></template></head><body></body></html>
  unexpected-token 33-36|unexpected-closed-token 44-47|unexpected-closed-token 51-58
"<template><b><\/head>x"
  <!DOCTYPE html><html><head><template><b>x</b></template></head><body></body></html>
  unexpected-closed-token 37-40
"<template><html a=b>x<\/head>y"
  <!DOCTYPE html><html><head><template>xy</template></head><body></body></html>
  unexpected-token 33-36|unexpected-closed-token 45-48
"<template><html a=b><\/body>z"
  <!DOCTYPE html><html><head><template>z</template></head><body></body></html>
  unexpected-token 33-36|no-body-element-in-scope 44-47
"<template><html a=b><\/html>z"
  <!DOCTYPE html><html><head><template>z</template></head><body></body></html>
  unexpected-token 33-36|no-body-element-in-scope 44-47
"<template><\/head><\/p>"
  <!DOCTYPE html><html><head><template></template></head><body></body></html>
  unexpected-closed-token 34-37|unexpected-closed-token 41
"<object><\/body>x"
  <!DOCTYPE html><html><head></head><body><object>x</object></body></html>
  no-body-element-in-scope 32-35
"<marquee><\/html>x"
  <!DOCTYPE html><html><head></head><body><marquee>x</marquee></body></html>
  no-body-element-in-scope 33-36
"<applet><\/body><p>"
  <!DOCTYPE html><html><head></head><body><applet><p></p></applet></body></html>
  no-body-element-in-scope 32-35
"<select><\/body>x"
  <!DOCTYPE html><html><head></head><body><select>x</select></body></html>
  no-body-element-in-scope 32-35
"<div><\/body>x"
  <!DOCTYPE html><html><head></head><body><div>x</div></body></html>
  
"<table><td><\/body>x"
  <!DOCTYPE html><html><head></head><body><table><tbody><tr><td>x</td></tr></tbody></table></body></html>
  unexpected-token 30-31|unexpected-closed-token 35-38
"<template><td><\/body>x"
  <!DOCTYPE html><html><head></head><body><template><td>x</td></template></body></html>
  unexpected-closed-token 38-41
"<table><td><\/col>x"
  <!DOCTYPE html><html><head></head><body><table><tbody><tr><td>x</td></tr></tbody></table></body></html>
  unexpected-token 30-31|unexpected-closed-token 35-37
"<table><td><\/caption>x"
  <!DOCTYPE html><html><head></head><body><table><tbody><tr><td>x</td></tr></tbody></table></body></html>
  unexpected-token 30-31|unexpected-closed-token 35-41
"<table><td><\/html>x"
  <!DOCTYPE html><html><head></head><body><table><tbody><tr><td>x</td></tr></tbody></table></body></html>
  unexpected-token 30-31|unexpected-closed-token 35-38
"<object><\/head>x<applet><\/head>y"
  <!DOCTYPE html><html><head></head><body><object>x<applet>y</applet></object></body></html>
  unexpected-closed-token 32-35|unexpected-closed-token 48-51
