--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
highlight_string() colours php's token classes the way zend_highlight does
--DESCRIPTION--
The function was missing. php writes `<pre><code style="color: …">`, then each
token HTML-escaped in the colour of its class -- highlight.html for inline HTML,
highlight.comment, highlight.string for string pieces, highlight.default for a
token that carries a value (name, variable, number) and for the tags and magic
constants, highlight.keyword for keywords, operators and punctuation -- opening
a span only where the colour changes, and keeps scanning past
__halt_compiler(). Colours compare by value. $return = true answers the HTML
instead of printing it and true.
--FILE--
<?php
/* php's zend_highlight: each token HTML-escaped (a tab as four spaces) in the
 * colour of its class -- inline HTML, a comment, a string piece, the default
 * colour for a name, a variable, a number, a tag or a magic constant, the
 * keyword colour for keywords, operators and punctuation -- with a span opened
 * only where the colour changes. */
foreach ([
    "<?php\n\$a = \"x\$b\" . 1; // c\n\tif (\$a < 2 && true) { echo __LINE__; }\n?>\n<b>&</b>",
    "<?php __PROPERTY__; __CLASS__; (int) \$x; yield from \$g; \$\$v; \"\${n}\"; \"\$a[0]\"; \"\$a[k]\";",
    "<?php echo 1; __halt_compiler(); raw <b> data",
    "<?php \x01 \$a;",
    "<?php echo 'a\\'b'; ?>tail",
    "<?php\n/* unterminated",
    "<?php \"open string",
    "",
    "plain text",
    "#!/shebang\n<?php 1;",
    "<?php namespace A\\B; use C\\D as E; new \\F\\G(); match(1) { default => 2 }; enum X: int {}",
    "text <?php echo 1 ?> more <?= 2 ?>",
    "<?php echo <<<'N'\n  now \$x\n  N;\n",
] as $s) {
    var_dump(highlight_string($s));
    echo "\n";
}
echo "-- returned:\n";
var_dump(highlight_string("<?php echo 1;", true));
echo "-- one colour spelled by two settings shares a span:\n";
ini_set('highlight.string', '#007700');
highlight_string("<?php \"a\";");
echo "\n";
ini_set('highlight.default', '#000000');
highlight_string("<?php \$a;");
echo "\n";
?>
--EXPECT--
<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php
$a </span><span style="color: #007700">= </span><span style="color: #DD0000">"x</span><span style="color: #0000BB">$b</span><span style="color: #DD0000">" </span><span style="color: #007700">. </span><span style="color: #0000BB">1</span><span style="color: #007700">; </span><span style="color: #FF8000">// c
    </span><span style="color: #007700">if (</span><span style="color: #0000BB">$a </span><span style="color: #007700">&lt; </span><span style="color: #0000BB">2 </span><span style="color: #007700">&amp;&amp; </span><span style="color: #0000BB">true</span><span style="color: #007700">) { echo </span><span style="color: #0000BB">__LINE__</span><span style="color: #007700">; }
</span><span style="color: #0000BB">?&gt;
</span>&lt;b&gt;&amp;&lt;/b&gt;</code></pre>bool(true)

<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php __PROPERTY__</span><span style="color: #007700">; </span><span style="color: #0000BB">__CLASS__</span><span style="color: #007700">; (int) </span><span style="color: #0000BB">$x</span><span style="color: #007700">; yield from </span><span style="color: #0000BB">$g</span><span style="color: #007700">; $</span><span style="color: #0000BB">$v</span><span style="color: #007700">; </span><span style="color: #DD0000">"</span><span style="color: #007700">${</span><span style="color: #0000BB">n</span><span style="color: #007700">}</span><span style="color: #DD0000">"</span><span style="color: #007700">; </span><span style="color: #DD0000">"</span><span style="color: #0000BB">$a</span><span style="color: #007700">[</span><span style="color: #0000BB">0</span><span style="color: #007700">]</span><span style="color: #DD0000">"</span><span style="color: #007700">; </span><span style="color: #DD0000">"</span><span style="color: #0000BB">$a</span><span style="color: #007700">[</span><span style="color: #0000BB">k</span><span style="color: #007700">]</span><span style="color: #DD0000">"</span><span style="color: #007700">;</span></code></pre>bool(true)

<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php </span><span style="color: #007700">echo </span><span style="color: #0000BB">1</span><span style="color: #007700">; __halt_compiler(); </span><span style="color: #0000BB">raw </span><span style="color: #007700">&lt;</span><span style="color: #0000BB">b</span><span style="color: #007700">&gt; </span><span style="color: #0000BB">data</span></code></pre>bool(true)

<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php </span><span style="color: #007700"> </span><span style="color: #0000BB">$a</span><span style="color: #007700">;</span></code></pre>bool(true)

<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php </span><span style="color: #007700">echo </span><span style="color: #DD0000">'a\'b'</span><span style="color: #007700">; </span><span style="color: #0000BB">?&gt;</span>tail</code></pre>bool(true)

<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php
</span><span style="color: #FF8000">/* unterminated</span></code></pre>bool(true)

<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php </span><span style="color: #DD0000">"open string</span></code></pre>bool(true)

<pre><code style="color: #000000"></code></pre>bool(true)

<pre><code style="color: #000000">plain text</code></pre>bool(true)

<pre><code style="color: #000000">#!/shebang
<span style="color: #0000BB">&lt;?php 1</span><span style="color: #007700">;</span></code></pre>bool(true)

<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php </span><span style="color: #007700">namespace </span><span style="color: #0000BB">A\B</span><span style="color: #007700">; use </span><span style="color: #0000BB">C\D </span><span style="color: #007700">as </span><span style="color: #0000BB">E</span><span style="color: #007700">; new </span><span style="color: #0000BB">\F\G</span><span style="color: #007700">(); match(</span><span style="color: #0000BB">1</span><span style="color: #007700">) { default =&gt; </span><span style="color: #0000BB">2 </span><span style="color: #007700">}; enum </span><span style="color: #0000BB">X</span><span style="color: #007700">: </span><span style="color: #0000BB">int </span><span style="color: #007700">{}</span></code></pre>bool(true)

<pre><code style="color: #000000">text <span style="color: #0000BB">&lt;?php </span><span style="color: #007700">echo </span><span style="color: #0000BB">1 ?&gt;</span> more <span style="color: #0000BB">&lt;?= 2 ?&gt;</span></code></pre>bool(true)

<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php </span><span style="color: #007700">echo &lt;&lt;&lt;'N'
</span><span style="color: #DD0000">  now $x
</span><span style="color: #007700">  N;
</span></code></pre>bool(true)

-- returned:
string(207) "<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php </span><span style="color: #007700">echo </span><span style="color: #0000BB">1</span><span style="color: #007700">;</span></code></pre>"
-- one colour spelled by two settings shares a span:
<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php </span><span style="color: #007700">"a";</span></code></pre>
<pre><code style="color: #000000">&lt;?php $a<span style="color: #007700">;</span></code></pre>
