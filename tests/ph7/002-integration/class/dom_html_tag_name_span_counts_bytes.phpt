--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A tag name's error span runs from its first column for its length in bytes
--FILE--
<?php
foreach (["</apé</p><b", "<!doctype html><b>é</c>", "<!doctype html></é>x", "<!doctype html><p><tablé></p>", "<!doctype html><table><dié>", "<!doctype html><select><ñ>", "<!doctype html></brñ>", "<!doctype html><body></tdé>", "<!doctype html><frameset><é>", "<!doctype html><template></é\0>"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString($s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<\/ap\u00e9<\/p><b"
  <html><head></head><body></body></html>
  unexpected-token-in-initial-mode 3-7|unexpected-closed-token-in-before-html-mode 3-7
"<!doctype html><b>\u00e9<\/c>"
  <!DOCTYPE html><html><head></head><body><b>é</b></body></html>
  unexpected-closed-token 22
"<!doctype html><\/\u00e9>x"
  <!DOCTYPE html><!--é--><html><head></head><body>x</body></html>
  
"<!doctype html><p><tabl\u00e9><\/p>"
  <!DOCTYPE html><html><head></head><body><p><tablé></tablé></p></body></html>
  unexpected-element-in-open-elements-stack 28
"<!doctype html><table><di\u00e9>"
  <!DOCTYPE html><html><head></head><body><dié></dié><table></table></body></html>
  
"<!doctype html><select><\u00f1>"
  <!DOCTYPE html><html><head></head><body><select>&lt;ñ&gt;</select></body></html>
  
"<!doctype html><\/br\u00f1>"
  <!DOCTYPE html><html><head></head><body></body></html>
  unexpected-closed-token-in-before-html-mode 18-21
"<!doctype html><body><\/td\u00e9>"
  <!DOCTYPE html><html><head></head><body></body></html>
  unexpected-closed-token 24-27
"<!doctype html><frameset><\u00e9>"
  <!DOCTYPE html><html><head></head><frameset></frameset></html>
  
"<!doctype html><template><\/\u00e9\u0000>"
  <!DOCTYPE html><html><head><template><!--é�--></template></head><body></body></html>
  
