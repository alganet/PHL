--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument reports the tags the frameset and after-body modes refuse
--DESCRIPTION--
Every tag the three frameset modes drop raises unexpected-token at its name:
a stray start tag, an end tag other than </frameset> (and </frameset> itself
once only the root is open), a </noframes> with none open. Past the frameset,
lexbor answers a </noframes> from the head's rules under the head's name, and
a </html> after </html> with no-body-element-in-scope. In the two after-body
modes a tag raises unexpected-token before it is handed back to the body; an
<html> start tag is the body's (one error, the merge) and a second </html>
raises nothing.
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) {
    if (str_contains($str, 'tree error')) {
        $errs[] = preg_replace('/^.*tree error (\S+) in Entity, line: \d+, column: ([\d-]+).*$/', '$1 $2', $str);
    }
    return true;
});
$cases = ["<frameset><p>", "<frameset></p>", "<frameset><head>", "<frameset></body>", "<frameset></noframes>",
          "<frameset><frameset></frameset></frameset><p>", "<html><frameset></frameset></frameset>",
          "<frameset></frameset><p>", "<frameset></frameset><frame>", "<frameset></frameset></body>",
          "<frameset></frameset></noframes>", "<frameset></frameset><frameset>",
          "<frameset></frameset></html><p>", "<frameset></frameset></html></html>",
          "<frameset></frameset></html></noframes>", "<frameset></frameset></html></frameset>",
          "<frameset><noframes>x</noframes><frame>", "<body></body><p>", "<body></body></body>",
          "<body></body></br>", "<body></body><html c=d>", "<body></body></html><p>",
          "<body></body></html></body>", "<body></body></html></html>", "<body></body><body a=b>",
          "<body></body><template></template>"];
foreach ($cases as $c) {
    $errs = [];
    $html = Dom\HTMLDocument::createFromString("<!doctype html>$c")->saveHtml();
    echo json_encode($c), ": ", implode(' | ', $errs), "\n  ", substr($html, 15), "\n";
}

--EXPECT--
"<frameset><p>": unexpected-token 27
  <html><head></head><frameset></frameset></html>
"<frameset><\/p>": unexpected-token 28
  <html><head></head><frameset></frameset></html>
"<frameset><head>": unexpected-token 27-30
  <html><head></head><frameset></frameset></html>
"<frameset><\/body>": unexpected-token 28-31
  <html><head></head><frameset></frameset></html>
"<frameset><\/noframes>": unexpected-token 28-35
  <html><head></head><frameset></frameset></html>
"<frameset><frameset><\/frameset><\/frameset><p>": unexpected-token 59
  <html><head></head><frameset><frameset></frameset></frameset></html>
"<html><frameset><\/frameset><\/frameset>": unexpected-token 45-52
  <html><head></head><frameset></frameset></html>
"<frameset><\/frameset><p>": unexpected-token 38
  <html><head></head><frameset></frameset></html>
"<frameset><\/frameset><frame>": unexpected-token 38-42
  <html><head></head><frameset></frameset></html>
"<frameset><\/frameset><\/body>": unexpected-token 39-42
  <html><head></head><frameset></frameset></html>
"<frameset><\/frameset><\/noframes>": unexpected-closed-token-in-head-mode 39-46
  <html><head></head><frameset></frameset></html>
"<frameset><\/frameset><frameset>": unexpected-token 38-45
  <html><head></head><frameset></frameset></html>
"<frameset><\/frameset><\/html><p>": unexpected-token 45
  <html><head></head><frameset></frameset></html>
"<frameset><\/frameset><\/html><\/html>": no-body-element-in-scope 46-49
  <html><head></head><frameset></frameset></html>
"<frameset><\/frameset><\/html><\/noframes>": unexpected-closed-token-in-head-mode 46-53
  <html><head></head><frameset></frameset></html>
"<frameset><\/frameset><\/html><\/frameset>": unexpected-token 46-53
  <html><head></head><frameset></frameset></html>
"<frameset><noframes>x<\/noframes><frame>": 
  <html><head></head><frameset><noframes>x</noframes><frame></frameset></html>
"<body><\/body><p>": unexpected-token 30
  <html><head></head><body><p></p></body></html>
"<body><\/body><\/body>": unexpected-token 31-34
  <html><head></head><body></body></html>
"<body><\/body><\/br>": unexpected-token 31-32
  <html><head></head><body><br></body></html>
"<body><\/body><html c=d>": unexpected-token 30-33
  <html c="d"><head></head><body></body></html>
"<body><\/body><\/html><p>": unexpected-token 37
  <html><head></head><body><p></p></body></html>
"<body><\/body><\/html><\/body>": unexpected-token 38-41
  <html><head></head><body></body></html>
"<body><\/body><\/html><\/html>": 
  <html><head></head><body></body></html>
"<body><\/body><body a=b>": unexpected-token 30-33 | unexpected-token 30-33
  <html><head></head><body a="b"></body></html>
"<body><\/body><template><\/template>": unexpected-token 30-37
  <html><head></head><body><template></template></body></html>
