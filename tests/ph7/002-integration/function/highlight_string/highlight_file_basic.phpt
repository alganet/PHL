--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
highlight_file() and show_source() highlight a file and refuse one they cannot open
--DESCRIPTION--
Both functions were missing. A file is highlighted as highlight_string() would
highlight its text, without its shebang line, and $return = true answers the HTML.
A path that cannot be opened is php's stream warning, then "Failed opening '<path>'
for highlighting", and false.
--FILE--
<?php
/* highlight_file() and its alias show_source() highlight a FILE, skipping its
 * shebang line the way the compiler does; one they cannot open is php's two
 * warnings and false. */
$d = sys_get_temp_dir() . '/phlt-hl-' . getmypid();
@mkdir($d);
$f = "$d/src.php";
file_put_contents($f, "#!/usr/bin/env php\n<?php\n// note\necho \"hi\";\n");
var_dump(highlight_file($f));
echo "\n";
var_dump(show_source($f, true));
set_error_handler(function ($no, $msg) use ($d) {
    echo "  warning: ", str_replace([$d, strtr($d, '/', '\\')], 'DIR', $msg), "\n";
    return true;
});
var_dump(highlight_file("$d/missing.php"));
var_dump(show_source("$d/missing.php", true));
unlink($f);
rmdir($d);
echo (new ReflectionFunction('highlight_file'))->getParameters()[1], "\n";
?>
--EXPECT--
<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php
</span><span style="color: #FF8000">// note
</span><span style="color: #007700">echo </span><span style="color: #DD0000">"hi"</span><span style="color: #007700">;
</span></code></pre>bool(true)

string(255) "<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php
</span><span style="color: #FF8000">// note
</span><span style="color: #007700">echo </span><span style="color: #DD0000">"hi"</span><span style="color: #007700">;
</span></code></pre>"
  warning: highlight_file(DIR/missing.php): Failed to open stream: No such file or directory
  warning: highlight_file(): Failed opening 'DIR/missing.php' for highlighting
bool(false)
  warning: show_source(DIR/missing.php): Failed to open stream: No such file or directory
  warning: show_source(): Failed opening 'DIR/missing.php' for highlighting
bool(false)
Parameter #1 [ <optional> bool $return = false ]
