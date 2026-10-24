--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
parse_url() decides a URL's shape at the first ':', reads an authority port of at most five bytes, and applies php's drive-letter rule after file:///
--FILE--
<?php
/* parse_url() follows php's parser step for step: the first ':' decides the
 * shape before a leading "//" does, an authority's port is at most five bytes
 * read the way C's strtol reads them, and after "file:///" the drive-letter
 * rule looks only at whether the fifth byte is a ':'. */
foreach ([
    '//a/b:80', '//host:0x1..0', '//hosthttp:8080host0a=1', '//host:8080:8080frag..', '//host: 8', '//host:+8/x',
    '//host:-0', '//host:-1', '//[::1]http\\x', '//[::1]:8080/p', 'file:///::a=1', 'file:///c:/dir/f.txt',
    'file:///#::80@host]:', 'file:///|:/x', 'a:80', 'a:80?q', 'a:123456', '//u:p@h:81/x?y#z', '', '?', 'mailto:me@x.com',
] as $purU) {
    echo json_encode($purU), ' => ', json_encode(parse_url($purU)), ' ', json_encode(parse_url($purU, PHP_URL_PORT)), "\n";
}
?>
--EXPECT--
"\/\/a\/b:80" => {"host":"a","port":80,"path":"\/b:80"} 80
"\/\/host:0x1..0" => false false
"\/\/hosthttp:8080host0a=1" => false false
"\/\/host:8080:8080frag.." => false false
"\/\/host: 8" => {"host":"host","port":8} 8
"\/\/host:+8\/x" => {"host":"host","port":8,"path":"\/x"} 8
"\/\/host:-0" => {"host":"host","port":0} 0
"\/\/host:-1" => false false
"\/\/[::1]http\\x" => false false
"\/\/[::1]:8080\/p" => {"host":"[::1]","port":8080,"path":"\/p"} 8080
"file:\/\/\/::a=1" => {"scheme":"file","path":"::a=1"} null
"file:\/\/\/c:\/dir\/f.txt" => {"scheme":"file","path":"c:\/dir\/f.txt"} null
"file:\/\/\/#::80@host]:" => {"scheme":"file","fragment":"::80@host]:"} null
"file:\/\/\/|:\/x" => {"scheme":"file","path":"|:\/x"} null
"a:80" => {"host":"a","port":80} 80
"a:80?q" => {"scheme":"a","path":"80","query":"q"} null
"a:123456" => {"scheme":"a","path":"123456"} null
"\/\/u:p@h:81\/x?y#z" => {"host":"h","port":81,"user":"u","pass":"p","path":"\/x","query":"y","fragment":"z"} 81
"" => {"path":""} null
"?" => {"query":""} null
"mailto:me@x.com" => {"scheme":"mailto","path":"me@x.com"} null
