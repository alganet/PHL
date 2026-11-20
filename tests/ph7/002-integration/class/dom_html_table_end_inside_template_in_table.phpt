--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A </table> inside a template inside a table never closes that table
--FILE--
<?php
foreach (["<foreignObject><table><template><a></table></math><b>", "<table><template><a></table>x", "<table><template><div><p></table>y", "<table><template></table>z", "<table><template><tr></table>w", "<table><td><div></table>v", "<table><caption><b></table>u", "<table><colgroup></table>t", "<div></table>s", "<table><template><td><a></table>r", "<table><b></table>q"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<foreignObject><table><template><a><\/table><\/math><b>"
  <!DOCTYPE html><html><head></head><body><foreignobject><table><template><a><b></b></a></template></table></foreignobject></body></html>
  unexpected-closed-token 59-63|unexpected-closed-token 67-70
"<table><template><a><\/table>x"
  <!DOCTYPE html><html><head></head><body><table><template><a>x</a></template></table></body></html>
  unexpected-closed-token 44-48
"<table><template><div><p><\/table>y"
  <!DOCTYPE html><html><head></head><body><table><template><div><p>y</p></div></template></table></body></html>
  unexpected-closed-token 49-53
"<table><template><\/table>z"
  <!DOCTYPE html><html><head></head><body><table><template>z</template></table></body></html>
  unexpected-closed-token 41-45
"<table><template><tr><\/table>w"
  <!DOCTYPE html><html><head></head><body><table><template><tr></tr>w</template></table></body></html>
  missing-element-in-scope 45-49
"<table><td><div><\/table>v"
  <!DOCTYPE html><html><head></head><body><table><tbody><tr><td><div></div></td></tr></tbody></table>v</body></html>
  unexpected-token 30-31|missing-element-in-open-elements-stack 40-44
"<table><caption><b><\/table>u"
  <!DOCTYPE html><html><head></head><body><table><caption><b></b></caption></table>u</body></html>
  unexpected-element-in-open-elements-stack 43-47
"<table><colgroup><\/table>t"
  <!DOCTYPE html><html><head></head><body><table><colgroup></colgroup></table>t</body></html>
  
"<div><\/table>s"
  <!DOCTYPE html><html><head></head><body><div>s</div></body></html>
  unexpected-closed-token 29-33
"<table><template><td><a><\/table>r"
  <!DOCTYPE html><html><head></head><body><table><template><td><a>r</a></td></template></table></body></html>
  unexpected-closed-token 48-52
"<table><b><\/table>q"
  <!DOCTYPE html><html><head></head><body><b></b><table></table><b>q</b></body></html>
  
