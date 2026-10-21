--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_meta_tags() reads <meta name content> pairs with php's own tokenizer
--FILE--
<?php
// php's own meta-tag tokenizer, quirks and all: a quoted value stops at `<` or
// `>`, a NUL between tokens ends the walk, `</head>` stops it, names are
// lower-cased with `.\+*?[^]$() ` made `_`, and a numeric name is an int key.
$d = str_replace('\\', '/', sys_get_temp_dir()) . '/phl_meta_' . getmypid();
@mkdir($d);
set_error_handler(function ($no, $msg) use ($d) {
    if (!(error_reporting() & $no)) return true;
    echo "W: ", str_replace([$d, str_replace('/', '\\', $d)], 'D', $msg), "\n";
    return true;
});
$docs = [
  'basic' => "<html><head><meta name=\"Author\" content=\"Ana\">\n<META NAME='keywords' CONTENT='php, html'>\n<meta name=geo.position content=1.2;3.4>\n</head><body><meta name=\"after\" content=\"x\"></body>\n",
  'no trailing byte' => "<meta name=\"a\" content=\"1\"><meta name=\"b\" content=\"2\">",
  'trailing newline' => "<meta name=\"a\" content=\"1\"><meta name=\"b\" content=\"2\">\n",
  'unsafe chars' => "<meta name=\"a.b+c*d?e[f^g]h\$i(j)k l\" content=\"v\">\n<meta name=\"x\\\\y\" content=\"w\">\n",
  'numeric names' => "<meta name=\"123\" content=\"n\"><meta name=\"05\" content=\"z\"><meta name=\"-7\" content=\"m\">\n",
  'duplicates and order' => "<meta content=\"first\" name=\"dup\"><meta name=\"dup\" content=\"second\"><meta name=\"nocontent\">\n",
  'nul top level' => "<meta name=\"a\" content=\"1\">\0<meta name=\"b\" content=\"2\">\n",
  'nul in name' => "<meta name=ab\0cd content=\"1\"><meta name=\"z\" content=\"2\">\n",
  'high bytes' => "<meta name=\"caf\xC3\xA9\" content=\"\xE9t\xE9\"><meta name=n\xE9w content=x>\n",
  'quote quirks' => "<meta name=\"a content=\"1\"><meta name=\"b\" content=\"it's\">\n<meta name='c' content=\"x>y\">\n",
  'http-equiv and spaces' => "<meta http-equiv=\"refresh\" content=\"5\"><meta  name = \"sp\"  content = \"aced\" >\n",
  'slash close' => "<meta name=\"self\" content=\"closing\"/>\n<meta name=\"t\" content=\"u\" />\n",
];
foreach ($docs as $label => $html) {
  file_put_contents("$d/f.html", $html);
  echo "== $label\n"; var_dump(get_meta_tags("$d/f.html"));
}
echo "== missing\n"; var_dump(get_meta_tags("$d/none.html"));
echo "== empty\n"; try { var_dump(get_meta_tags('')); } catch (Throwable $t) { echo get_class($t), ': ', $t->getMessage(), "\n"; }
echo "== nul path\n"; try { var_dump(get_meta_tags("a\0b")); } catch (Throwable $t) { echo get_class($t), ': ', $t->getMessage(), "\n"; }
file_put_contents("$d/f.html", "<meta name=inc content=yes>\n");
set_include_path($d); chdir('/'); echo "== include path\n"; var_dump(get_meta_tags('f.html', true)); var_dump(get_meta_tags('f.html'));
echo "== data url\n"; var_dump(get_meta_tags('data://text/plain,<meta name=d content=e>x'));
echo new ReflectionFunction('get_meta_tags');
unlink("$d/f.html"); rmdir($d);
--EXPECT--
== basic
array(3) {
  ["author"]=>
  string(3) "Ana"
  ["keywords"]=>
  string(9) "php, html"
  ["geo_position"]=>
  string(3) "1.2"
}
== no trailing byte
array(2) {
  ["a"]=>
  string(1) "1"
  ["b"]=>
  string(1) "2"
}
== trailing newline
array(2) {
  ["a"]=>
  string(1) "1"
  ["b"]=>
  string(1) "2"
}
== unsafe chars
array(2) {
  ["a_b_c_d_e_f_g_h_i_j_k_l"]=>
  string(1) "v"
  ["x__y"]=>
  string(1) "w"
}
== numeric names
array(3) {
  [123]=>
  string(1) "n"
  ["05"]=>
  string(1) "z"
  [-7]=>
  string(1) "m"
}
== duplicates and order
array(2) {
  ["dup"]=>
  string(6) "second"
  ["nocontent"]=>
  string(0) ""
}
== nul top level
array(1) {
  ["a"]=>
  string(1) "1"
}
== nul in name
array(2) {
  ["ab"]=>
  string(1) "1"
  ["z"]=>
  string(1) "2"
}
== high bytes
array(2) {
  ["cafÃ©"]=>
  string(3) "été"
  ["n"]=>
  string(1) "x"
}
== quote quirks
array(3) {
  ["a_content="]=>
  string(0) ""
  ["b"]=>
  string(4) "it's"
  ["c"]=>
  string(1) "x"
}
== http-equiv and spaces
array(0) {
}
== slash close
array(2) {
  ["self"]=>
  string(7) "closing"
  ["t"]=>
  string(1) "u"
}
== missing
W: get_meta_tags(D/none.html): Failed to open stream: No such file or directory
bool(false)
== empty
ValueError: Path must not be empty
== nul path
ValueError: get_meta_tags(): Argument #1 ($filename) must not contain any null bytes
== include path
array(1) {
  ["inc"]=>
  string(3) "yes"
}
W: get_meta_tags(f.html): Failed to open stream: No such file or directory
bool(false)
== data url
array(1) {
  ["d"]=>
  string(1) "e"
}
Function [ <internal:standard> function get_meta_tags ] {

  - Parameters [2] {
    Parameter #0 [ <required> string $filename ]
    Parameter #1 [ <optional> bool $use_include_path = false ]
  }
  - Return [ array|false ]
}
