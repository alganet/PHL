--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: a <template> written after </head> goes into the head
--DESCRIPTION--
A <template> met in the after-head mode is a head element like <meta> or
<title>: an unexpected-token, then the head is pushed, the template opened
inside it, and the head taken off the stack again under the open template.
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) { if (str_contains($str, 'tree error')) $errs[] = preg_replace('/^.*tree error (\S+) in Entity, line: \d+, column: ([\d-]+).*$/', '$1 $2', $str); return true; });
foreach (["<head></head><template>", "<head></head><template>x</template>", "<head></head><template></template><meta>", "<head></head><template><meta></template>x"] as $c) {
  $errs = [];
  $h = Dom\HTMLDocument::createFromString("<!doctype html>$c")->saveHtml();
  echo str_pad(json_encode($c), 46), implode(' | ', $errs), "\n    ", substr($h, 15), "\n";
}

--EXPECT--
"<head><\/head><template>"                    unexpected-token 30-37
    <html><head><template></template></head><body></body></html>
"<head><\/head><template>x<\/template>"       unexpected-token 30-37
    <html><head><template>x</template></head><body></body></html>
"<head><\/head><template><\/template><meta>"  unexpected-token 30-37 | unexpected-token 51-54
    <html><head><template></template><meta></head><body></body></html>
"<head><\/head><template><meta><\/template>x" unexpected-token 30-37
    <html><head><template><meta></template></head><body>x</body></html>
