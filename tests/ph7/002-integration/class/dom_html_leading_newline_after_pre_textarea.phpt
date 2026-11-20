--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The line feed right after a pre, listing or textarea start tag is dropped
--FILE--
<?php
foreach (["<textarea>\nx</textarea>", "<textarea>\n\nx</textarea>", "<textarea>\r\nx</textarea>", "<textarea>&#10;x</textarea>", "<pre>\ny</pre>", "<listing>\nz</listing>", "<textarea>\n</textarea>", "<textarea></textarea>", "<textarea> \nx</textarea>", "<pre>\n\ny</pre>"] as $html) {
  $d = Dom\HTMLDocument::createFromString($html, LIBXML_NOERROR);
  $e = $d->body->firstChild;
  echo str_pad(bin2hex($html), 50), " => ", bin2hex($e->textContent), " | ", str_replace("\n", '\n', $d->saveHtml($e)), "\n";
}
$t = Dom\HTMLDocument::createEmpty();
$ta = $t->createElement('textarea'); $ta->innerHTML = "\nfrag"; echo bin2hex($ta->textContent), "\n";
foreach (["<pre><!---->\nx</pre>", "<pre>\n", "<table><pre>\nf</pre></table>", "<svg><pre>\ns</pre></svg>", "<svg><foreignObject><pre>\nq</pre></foreignObject></svg>", "<pre>a</pre>\nb", "<select><pre>\nz</pre></select>", "<listing>\n\n</listing>"] as $html) {
  $d = Dom\HTMLDocument::createFromString($html, LIBXML_NOERROR);
  echo str_pad(bin2hex($html), 60), " => ", str_replace("\n", '\n', $d->saveHtml($d->body)), "\n";
}
$p = Dom\HTMLDocument::createEmpty()->createElement('pre'); $p->innerHTML = "\nx"; echo bin2hex($p->textContent), "\n";
$l = new DOMDocument; $l->loadHTML("<pre>\nleg</pre>", LIBXML_NOERROR); echo bin2hex($l->getElementsByTagName('pre')[0]->textContent), "\n";
--EXPECT--
3c74657874617265613e0a783c2f74657874617265613e     => 78 | <textarea>x</textarea>
3c74657874617265613e0a0a783c2f74657874617265613e   => 0a78 | <textarea>\nx</textarea>
3c74657874617265613e0d0a783c2f74657874617265613e   => 78 | <textarea>x</textarea>
3c74657874617265613e262331303b783c2f74657874617265613e => 78 | <textarea>x</textarea>
3c7072653e0a793c2f7072653e                         => 79 | <pre>y</pre>
3c6c697374696e673e0a7a3c2f6c697374696e673e         => 7a | <listing>z</listing>
3c74657874617265613e0a3c2f74657874617265613e       =>  | <textarea></textarea>
3c74657874617265613e3c2f74657874617265613e         =>  | <textarea></textarea>
3c74657874617265613e200a783c2f74657874617265613e   => 200a78 | <textarea> \nx</textarea>
3c7072653e0a0a793c2f7072653e                       => 0a79 | <pre>\ny</pre>
0a66726167
3c7072653e3c212d2d2d2d3e0a783c2f7072653e                     => <body><pre><!---->\nx</pre></body>
3c7072653e0a                                                 => <body><pre></pre></body>
3c7461626c653e3c7072653e0a663c2f7072653e3c2f7461626c653e     => <body><pre>f</pre><table></table></body>
3c7376673e3c7072653e0a733c2f7072653e3c2f7376673e             => <body><svg></svg><pre>s</pre></body>
3c7376673e3c666f726569676e4f626a6563743e3c7072653e0a713c2f7072653e3c2f666f726569676e4f626a6563743e3c2f7376673e => <body><svg><foreignObject><pre>q</pre></foreignObject></svg></body>
3c7072653e613c2f7072653e0a62                                 => <body><pre>a</pre>\nb</body>
3c73656c6563743e3c7072653e0a7a3c2f7072653e3c2f73656c6563743e => <body><select><pre>z</pre></select></body>
3c6c697374696e673e0a0a3c2f6c697374696e673e                   => <body><listing>\n</listing></body>
0a78
0a6c6567
