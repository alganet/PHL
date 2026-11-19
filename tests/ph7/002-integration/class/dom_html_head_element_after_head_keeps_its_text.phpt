--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: a <title>, <style>, <script> or <noframes> after </head> keeps its text
--DESCRIPTION--
A head element written after the head is closed goes back into the head:
the head is pushed, the element inserted, and the head removed from the
stack wherever it sits -- so an element that holds text stays open above it
until its end tag, and its text is its own rather than the document's.
--FILE--
<?php
foreach (["<head></head><title>t</title>x", "<head></head><style>s</style><!--c-->", "<head></head><script>s</script>", "<head></head><noframes>n</noframes>", "<head></head><title>t</title><meta>", "<head></head> <title>t</title>"] as $c) {
  echo str_pad(json_encode($c), 44), substr(Dom\HTMLDocument::createFromString("<!doctype html>$c", LIBXML_NOERROR)->saveHtml(), 15), "\n";
}

--EXPECT--
"<head><\/head><title>t<\/title>x"          <html><head><title>t</title></head><body>x</body></html>
"<head><\/head><style>s<\/style><!--c-->"   <html><head><style>s</style></head><!--c--><body></body></html>
"<head><\/head><script>s<\/script>"         <html><head><script>s</script></head><body></body></html>
"<head><\/head><noframes>n<\/noframes>"     <html><head><noframes>n</noframes></head><body></body></html>
"<head><\/head><title>t<\/title><meta>"     <html><head><title>t</title><meta></head><body></body></html>
"<head><\/head> <title>t<\/title>"          <html><head><title>t</title></head> <body></body></html>
