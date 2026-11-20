--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A MathML or SVG <colgroup> is not closed as a column group
--FILE--
<?php
foreach (["<math><colgroup><colgroup>x</desc><colgroup>", "<svg><a><colgroup>x</html></tbody><math>", "<svg><colgroup>x</svg>y", "<math><colgroup> z", "<table><svg><colgroup>q</svg>r", "<math><colgroup><col>t"] as $s) {
  $errs = [];
  set_error_handler(function ($no, $str) use (&$errs) { if (strpos($str, 'tree error') !== false) $errs[] = preg_replace('/^.*?tree error /', '', preg_replace('/ in Entity, line: (\d+), column: ([\d-]+).*$/', ' $2', $str)); return true; });
  $d = Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n  ", implode('|', $errs), "\n";
}
--EXPECT--
"<math><colgroup><colgroup>x<\/desc><colgroup>"
  <!DOCTYPE html><html><head></head><body><math><colgroup><colgroup>x<colgroup></colgroup></colgroup></colgroup></math></body></html>
  unexpected-element-in-open-elements-stack 51-54|unexpected-closed-token 51-54
"<svg><a><colgroup>x<\/html><\/tbody><math>"
  <!DOCTYPE html><html><head></head><body><svg><a><colgroup>x<math></math></colgroup></a></svg></body></html>
  unexpected-element-in-open-elements-stack 43-46|unexpected-element-in-open-elements-stack 43-46|unexpected-element-in-open-elements-stack 50-54|unexpected-token 50-54|unexpected-element-in-open-elements-stack 50-54|unexpected-closed-token 50-54
"<svg><colgroup>x<\/svg>y"
  <!DOCTYPE html><html><head></head><body><svg><colgroup>x</colgroup></svg>y</body></html>
  unexpected-element-in-open-elements-stack 40-42
"<math><colgroup> z"
  <!DOCTYPE html><html><head></head><body><math><colgroup> z</colgroup></math></body></html>
  
"<table><svg><colgroup>q<\/svg>r"
  <!DOCTYPE html><html><head></head><body><svg><colgroup>q</colgroup></svg>r<table></table></body></html>
  unexpected-element-in-open-elements-stack 47-49
"<math><colgroup><col>t"
  <!DOCTYPE html><html><head></head><body><math><colgroup><col>t</col></colgroup></math></body></html>
  
