--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A </noscript> in the body walks out from the current node and stops at a special element
--FILE--
<?php
foreach (["<noscript><div><option></noscript>\n", "<noscript><p></noscript>x", "<noscript><div></noscript>y", "<noscript><span></noscript>z", "<noscript></noscript>w", "<div><noscript><b></noscript>v"] as $s) {
  $d = @Dom\HTMLDocument::createFromString('<!doctype html><body>' . $s);
  echo json_encode($s), "\n  ", $d->saveHtml(), "\n";
}
--EXPECT--
"<noscript><div><option><\/noscript>\n"
  <!DOCTYPE html><html><head></head><body><noscript><div><option>
</option></div></noscript></body></html>
"<noscript><p><\/noscript>x"
  <!DOCTYPE html><html><head></head><body><noscript><p>x</p></noscript></body></html>
"<noscript><div><\/noscript>y"
  <!DOCTYPE html><html><head></head><body><noscript><div>y</div></noscript></body></html>
"<noscript><span><\/noscript>z"
  <!DOCTYPE html><html><head></head><body><noscript><span></span></noscript>z</body></html>
"<noscript><\/noscript>w"
  <!DOCTYPE html><html><head></head><body><noscript></noscript>w</body></html>
"<div><noscript><b><\/noscript>v"
  <!DOCTYPE html><html><head></head><body><div><noscript><b></b></noscript><b>v</b></div></body></html>
