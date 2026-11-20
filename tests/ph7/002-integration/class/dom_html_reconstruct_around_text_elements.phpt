--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Where a closed formatting element is reopened around noscript, textarea, plaintext and an empty title
--FILE--
<?php
foreach (["<p><a></p><title>", "<p><a></p><title></title>x", "<p><a></p><textarea>z</textarea>", "<p><a></p><textarea></textarea>", "<p><a></p><textarea>\nz", "<p><a></p><noscript>n</noscript>", "<p><a></p><noscript></noscript>", "<p><a></p><xmp>q</xmp>", "<p><a></p><iframe>r</iframe>", "<p><a></p><noembed>s</noembed>", "<p><a></p><style>t</style>", "<p><a></p><script>u</script>", "<p><a></p><plaintext>v", "<p><a></p><title>w", "<p><a></p><textarea>", "<p><a></p><noframes>y</noframes>"] as $s) {
  $d = @Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n";
}
--EXPECT--
"<p><a><\/p><title>"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><title></title></body></html>
"<p><a><\/p><title><\/title>x"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><title></title><a>x</a></body></html>
"<p><a><\/p><textarea>z<\/textarea>"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><textarea><a>z</a></textarea></body></html>
"<p><a><\/p><textarea><\/textarea>"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><textarea></textarea></body></html>
"<p><a><\/p><textarea>\nz"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><textarea><a>z</a></textarea></body></html>
"<p><a><\/p><noscript>n<\/noscript>"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><a><noscript>n</noscript></a></body></html>
"<p><a><\/p><noscript><\/noscript>"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><a><noscript></noscript></a></body></html>
"<p><a><\/p><xmp>q<\/xmp>"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><a><xmp>q</xmp></a></body></html>
"<p><a><\/p><iframe>r<\/iframe>"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><iframe>r</iframe></body></html>
"<p><a><\/p><noembed>s<\/noembed>"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><noembed>s</noembed></body></html>
"<p><a><\/p><style>t<\/style>"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><style>t</style></body></html>
"<p><a><\/p><script>u<\/script>"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><script>u</script></body></html>
"<p><a><\/p><plaintext>v"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><plaintext><a>v</a></plaintext></body></html>
"<p><a><\/p><title>w"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><title>w</title></body></html>
"<p><a><\/p><textarea>"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><textarea></textarea></body></html>
"<p><a><\/p><noframes>y<\/noframes>"
  <!DOCTYPE html><html><head></head><body><p><a></a></p><noframes>y</noframes></body></html>
