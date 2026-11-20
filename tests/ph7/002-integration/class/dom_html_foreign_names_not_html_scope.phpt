--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A MathML or SVG element named like an HTML scope or special element is neither
--FILE--
<?php
foreach (["<math><object></h1></desc></body></body>", "<svg><table></div>x", "<div><math><applet></div>x", "<ul><li><svg><td><li>x", "<b><svg><address></b>x", "<p><math><marquee></p>x", "<span><svg><div></span>x", "<dl><dd><math><p><dd>y", "<math><template></body>z"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<math><object><\/h1><\/desc><\/body><\/body>"
  <!DOCTYPE html><html><head></head><body><math><object></object></math></body></html>
  unexpected-element-in-open-elements-stack 38-39|unexpected-closed-token 38-39|unexpected-element-in-open-elements-stack 43-46|unexpected-closed-token 43-46|unexpected-element-in-open-elements-stack 50-53|unexpected-element-in-open-elements-stack 57-60|unexpected-token 57-60|unexpected-element-in-open-elements-stack 57-60
"<svg><table><\/div>x"
  <!DOCTYPE html><html><head></head><body><svg></svg>x<table></table></body></html>
  unexpected-token 28-32|unexpected-closed-token 36-38
"<div><math><applet><\/div>x"
  <!DOCTYPE html><html><head></head><body><div><math><applet></applet></math></div>x</body></html>
  unexpected-element-in-open-elements-stack 43-45|unexpected-element-in-open-elements-stack 43-45
"<ul><li><svg><td><li>x"
  <!DOCTYPE html><html><head></head><body><ul><li><svg><td></td></svg></li><li>x</li></ul></body></html>
  unexpected-token 40-41
"<b><svg><address><\/b>x"
  <!DOCTYPE html><html><head></head><body><b><svg><address></address></svg></b>x</body></html>
  unexpected-element-in-open-elements-stack 41|unexpected-element-in-open-elements-stack 41
"<p><math><marquee><\/p>x"
  <!DOCTYPE html><html><head></head><body><p><math><marquee></marquee></math></p>x</body></html>
  unexpected-token 42
"<span><svg><div><\/span>x"
  <!DOCTYPE html><html><head></head><body><span><svg></svg><div>x</div></span></body></html>
  unexpected-token 34-36|unexpected-closed-token 40-43
"<dl><dd><math><p><dd>y"
  <!DOCTYPE html><html><head></head><body><dl><dd><math></math><p></p></dd><dd>y</dd></dl></body></html>
  unexpected-token 37
"<math><template><\/body>z"
  <!DOCTYPE html><html><head></head><body><math><template>z</template></math></body></html>
  unexpected-element-in-open-elements-stack 40-43
