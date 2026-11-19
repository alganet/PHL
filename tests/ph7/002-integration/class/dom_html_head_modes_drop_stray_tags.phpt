--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: the head modes drop stray tags where they stand, under lexbor's names
--DESCRIPTION--
In the head, a second <head> and every end tag but </head>, </body>, </html>
and </br> are dropped in place, so the head stays open for what follows
(head-token-in-head-mode, unexpected-closed-token-in-head-mode). A
</template> with none open is template-closed-token-without-opening-in-head-mode.
After the head, a <head> is dropped (head-token-after-head-mode) and a head
element is an unexpected-token before it goes back into the head.
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) {
    if (str_contains($str, 'tree error')) {
        $errs[] = preg_replace('/^.*tree error (\S+) in Entity, line: \d+, column: ([\d-]+).*$/', '$1 $2', $str);
    }
    return true;
});
$cases = ["<head></p><!--c-->", "<head><head><!--c-->", "<head></div> <!--c-->", "<head></template><!--c-->",
          "<head></noscript>", "<head></title>", "<head><meta></meta>", "<head></br>", "<head></body>",
          "<head></html>", "<head></head></head>", "<head></head></p>", "<head></head><head><!--c-->",
          "<head></head></template>", "<head><template></template></template>", "<head></head><meta>",
          "<head></head><title>t</title>", "<html></p>", "</p>"];
foreach ($cases as $c) {
    $errs = [];
    $html = Dom\HTMLDocument::createFromString("<!doctype html>$c")->saveHtml();
    echo json_encode($c), ": ", implode(' | ', $errs), "\n  ", substr($html, 15), "\n";
}

--EXPECT--
"<head><\/p><!--c-->": unexpected-closed-token-in-head-mode 24
  <html><head><!--c--></head><body></body></html>
"<head><head><!--c-->": head-token-in-head-mode 23-26
  <html><head><!--c--></head><body></body></html>
"<head><\/div> <!--c-->": unexpected-closed-token-in-head-mode 24-26
  <html><head> <!--c--></head><body></body></html>
"<head><\/template><!--c-->": template-closed-token-without-opening-in-head-mode 24-31
  <html><head><!--c--></head><body></body></html>
"<head><\/noscript>": unexpected-closed-token-in-head-mode 24-31
  <html><head></head><body></body></html>
"<head><\/title>": unexpected-closed-token-in-head-mode 24-28
  <html><head></head><body></body></html>
"<head><meta><\/meta>": unexpected-closed-token-in-head-mode 30-33
  <html><head><meta></head><body></body></html>
"<head><\/br>": 
  <html><head></head><body><br></body></html>
"<head><\/body>": 
  <html><head></head><body></body></html>
"<head><\/html>": 
  <html><head></head><body></body></html>
"<head><\/head><\/head>": unexpected-closed-token 31-34
  <html><head></head><body></body></html>
"<head><\/head><\/p>": unexpected-closed-token 31
  <html><head></head><body></body></html>
"<head><\/head><head><!--c-->": head-token-after-head-mode 30-33
  <html><head></head><!--c--><body></body></html>
"<head><\/head><\/template>": template-closed-token-without-opening-in-head-mode 31-38
  <html><head></head><body></body></html>
"<head><template><\/template><\/template>": template-closed-token-without-opening-in-head-mode 45-52
  <html><head><template></template></head><body></body></html>
"<head><\/head><meta>": unexpected-token 30-33
  <html><head><meta></head><body></body></html>
"<head><\/head><title>t<\/title>": unexpected-token 30-34
  <html><head><title>t</title></head><body></body></html>
"<html><\/p>": unexpected-closed_token-in-before-head-mode 24
  <html><head></head><body></body></html>
"<\/p>": unexpected-closed-token-in-before-html-mode 18
  <html><head></head><body></body></html>
