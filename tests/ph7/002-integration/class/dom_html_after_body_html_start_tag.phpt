--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An <html> start tag after the body is the body's rule, and the mode stays after the body
--FILE--
<?php
foreach (["x</html><html a=b><title>", "</body><html a=b><p>", "</body><html a=b>x", "</body></html><html a=b><p>", "</body></html><html a=b>x", "</body><html a=b><!--c-->", "</body></html><html a=b><!--c-->", "</body><html a=b></html><b>", "</body><html a=b> <i>"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"x<\/html><html a=b><title>"
  <!DOCTYPE html><html a="b"><head></head><body>x<title></title></body></html>
  unexpected-token 31-34|unexpected-token 41-45
"<\/body><html a=b><p>"
  <!DOCTYPE html><html a="b"><head></head><body><p></p></body></html>
  unexpected-token 30-33|unexpected-token 40
"<\/body><html a=b>x"
  <!DOCTYPE html><html a="b"><head></head><body>x</body></html>
  unexpected-token 30-33
"<\/body><\/html><html a=b><p>"
  <!DOCTYPE html><html a="b"><head></head><body><p></p></body></html>
  unexpected-token 37-40|unexpected-token 47
"<\/body><\/html><html a=b>x"
  <!DOCTYPE html><html a="b"><head></head><body>x</body></html>
  unexpected-token 37-40
"<\/body><html a=b><!--c-->"
  <!DOCTYPE html><html a="b"><head></head><body></body><!--c--></html>
  unexpected-token 30-33
"<\/body><\/html><html a=b><!--c-->"
  <!DOCTYPE html><html a="b"><head></head><body></body></html><!--c-->
  unexpected-token 37-40
"<\/body><html a=b><\/html><b>"
  <!DOCTYPE html><html a="b"><head></head><body><b></b></body></html>
  unexpected-token 30-33|unexpected-token 47
"<\/body><html a=b> <i>"
  <!DOCTYPE html><html a="b"><head></head><body> <i></i></body></html>
  unexpected-token 30-33|unexpected-token 41
