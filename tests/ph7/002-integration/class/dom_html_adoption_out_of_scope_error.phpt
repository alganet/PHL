--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A formatting end tag whose element a table shuts out of scope is reported; one past a marker is not
--FILE--
<?php
foreach (["<i><i><table></i>", "<nobr></p></marquee><table></nobr></u><u>", "</div><b><table><span></b><td><nobr>", "<u><table></u><div></marquee><a>x", "<b><object></b>x", "<b><table><td></b>x", "<b><table><caption></b>x", "<b><template></b>x", "<a><svg><desc></a>x", "<b><table><tr></b>x", "<b><table><tbody></b><tr>x", "<b><applet><table></b>x", "<p><b><table></p>x"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<i><i><table><\/i>"
  <!DOCTYPE html><html><head></head><body><i><i><table></table></i></i></body></html>
  missing-element-in-scope 37
"<nobr><\/p><\/marquee><table><\/nobr><\/u><u>"
  <!DOCTYPE html><html><head></head><body><nobr><p></p><u></u><table></table></nobr></body></html>
  unexpected-closed-token 30|unexpected-closed-token 34-40|missing-element-in-scope 51-54
"<\/div><b><table><span><\/b><td><nobr>"
  <!DOCTYPE html><html><head></head><body><b><span></span><table><tbody><tr><td><nobr></nobr></td></tr></tbody></table></b></body></html>
  unexpected-closed-token 24-26|missing-element-in-scope 46|unexpected-token 49-50
"<u><table><\/u><div><\/marquee><a>x"
  <!DOCTYPE html><html><head></head><body><u><div><a>x</a></div><table></table></u></body></html>
  missing-element-in-scope 34|unexpected-closed-token 43-49
"<b><object><\/b>x"
  <!DOCTYPE html><html><head></head><body><b><object>x</object></b></body></html>
  
"<b><table><td><\/b>x"
  <!DOCTYPE html><html><head></head><body><b><table><tbody><tr><td>x</td></tr></tbody></table></b></body></html>
  unexpected-token 33-34
"<b><table><caption><\/b>x"
  <!DOCTYPE html><html><head></head><body><b><table><caption>x</caption></table></b></body></html>
  
"<b><template><\/b>x"
  <!DOCTYPE html><html><head></head><body><b><template>x</template></b></body></html>
  unexpected-closed-token 37
"<a><svg><desc><\/a>x"
  <!DOCTYPE html><html><head></head><body><a><svg><desc>x</desc></svg></a></body></html>
  unexpected-element-in-open-elements-stack 38|missing-element-in-scope 38
"<b><table><tr><\/b>x"
  <!DOCTYPE html><html><head></head><body><b>x<table><tbody><tr></tr></tbody></table></b></body></html>
  missing-element-in-scope 38
"<b><table><tbody><\/b><tr>x"
  <!DOCTYPE html><html><head></head><body><b>x<table><tbody><tr></tr></tbody></table></b></body></html>
  missing-element-in-scope 41
"<b><applet><table><\/b>x"
  <!DOCTYPE html><html><head></head><body><b><applet>x<table></table></applet></b></body></html>
  
"<p><b><table><\/p>x"
  <!DOCTYPE html><html><head></head><body><p><b></b></p><p></p><b>x</b><table></table></body></html>
  unexpected-element-in-open-elements-stack 29-33|unexpected-closed-token 37
