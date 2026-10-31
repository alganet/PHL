--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php_strip_whitespace and a returning highlight_file capture what their open prints
--FILE--
<?php
/* php_strip_whitespace() and highlight_file($file, true) start php's own
 * output buffer BEFORE they open the file, so whatever is printed while the
 * file is opened and read -- a userland wrapper's echo, the warnings of its
 * open and read -- leads the answer they return. highlight_file() closes the
 * file before it takes the buffer, php_strip_whitespace() after. When the open
 * fails, the buffer is flushed and the output arrives in order. The handler's
 * echo below lands wherever a displayed warning would. */
set_error_handler(function ($n, $s) { echo "[ERR $s]"; return true; });
class W {
  public $context;
  public static $src = "<?php echo 1; // c\n";
  public $pos = 0;
  function stream_open($p, $m, $o, &$op) { echo "[open]"; return true; }
  function stream_read($n) { echo "[read]"; $r = substr(self::$src, $this->pos, $n); $this->pos += strlen($r); return $r; }
  function stream_eof() { return $this->pos >= strlen(self::$src); }
  function stream_stat() { echo "[stat]"; return ['size' => strlen(self::$src)]; }
  function stream_set_option($o, $a, $b) { echo "[set_option]"; return false; }
  function stream_close() { echo "[close]"; }
  function url_stat($p, $f) { return ['size' => strlen(self::$src), 'mode' => 0100644]; }
}
class Bare {
  public $context;
  public $pos = 0;
  function stream_open($p, $m, $o, &$op) { return true; }
  function stream_read($n) { $r = substr("<?php 2;", $this->pos, $n); $this->pos += strlen($r); return $r; }
  function stream_eof() { return $this->pos >= 8; }
}
stream_wrapper_register('ww', 'W');
stream_wrapper_register('bare', 'Bare');
echo "-- php_strip_whitespace: "; var_dump(php_strip_whitespace('ww://a'));
echo "-- highlight_file, returned: "; var_dump(highlight_file('ww://b', true));
echo "-- highlight_file, printed: "; var_dump(highlight_file('ww://c'));
echo "\n-- bare php_strip_whitespace: "; var_dump(php_strip_whitespace('bare://d'));
echo "-- bare highlight_file: "; var_dump(highlight_file('bare://e', true));
echo "-- missing, php_strip_whitespace: "; var_dump(php_strip_whitespace('phl-no-such-file.php'));
echo "-- missing, highlight_file: "; var_dump(highlight_file('phl-no-such-file.php', true));
echo "-- inside the script's own buffer: ";
ob_start();
$r = php_strip_whitespace('ww://f');
$outer = ob_get_clean();
var_dump($r, $outer, ob_get_level());
echo "done\n";
--EXPECT--
-- php_strip_whitespace: [close]string(44) "[open][set_option][stat][read]<?php echo 1; "
-- highlight_file, returned: string(286) "[open][set_option][stat][read]<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php </span><span style="color: #007700">echo </span><span style="color: #0000BB">1</span><span style="color: #007700">; </span><span style="color: #FF8000">// c
</span></code></pre>[close]"
-- highlight_file, printed: [open][set_option][stat][read]<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php </span><span style="color: #007700">echo </span><span style="color: #0000BB">1</span><span style="color: #007700">; </span><span style="color: #FF8000">// c
</span></code></pre>[close]bool(true)

-- bare php_strip_whitespace: string(148) "[ERR php_strip_whitespace(): Bare::stream_set_option is not implemented!][ERR php_strip_whitespace(): Bare::stream_stat is not implemented!]<?php 2;"
-- bare highlight_file: string(258) "[ERR highlight_file(): Bare::stream_set_option is not implemented!][ERR highlight_file(): Bare::stream_stat is not implemented!]<pre><code style="color: #000000"><span style="color: #0000BB">&lt;?php 2</span><span style="color: #007700">;</span></code></pre>"
-- missing, php_strip_whitespace: [ERR php_strip_whitespace(phl-no-such-file.php): Failed to open stream: No such file or directory]string(0) ""
-- missing, highlight_file: [ERR highlight_file(phl-no-such-file.php): Failed to open stream: No such file or directory][ERR highlight_file(): Failed opening 'phl-no-such-file.php' for highlighting]bool(false)
-- inside the script's own buffer: string(44) "[open][set_option][stat][read]<?php echo 1; "
string(7) "[close]"
int(0)
done
