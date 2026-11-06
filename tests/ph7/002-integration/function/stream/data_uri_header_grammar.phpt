--TEST--
data:// reads its header with php's rfc2397 grammar and decodes a base64 payload strictly
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
$urls = ["data:,a+b%20c%2", "data:text/plain;BASE64,SGk=", "data:text/plain;base64,SGk", "data:text/plain;base64,S Gk=",
 "data:text/plain;a=1;mediatype=x;a=2,z", "data:text/plain;a=1;base64;b=2,SGk=", "data:;base64,SGk=", "data://text/plain;a,z",
 "data:text/plain;=v,z", "data:a/b/c;x=;y==,z", "data:text/plain;base64,SGk=\n", "data:/,slash", "data:;,x"];
foreach ($urls as $u) {
  $h = @fopen($u, "r");
  if (!$h) { echo json_encode($u), " => false ", error_get_last()['message'] ?? '', "\n"; error_clear_last(); continue; }
  $m = stream_get_meta_data($h);
  unset($m['wrapper_type'], $m['stream_type'], $m['mode'], $m['unread_bytes'], $m['seekable'], $m['uri']);
  echo json_encode($u), " => ", json_encode(stream_get_contents($h)), " ", json_encode($m), "\n";
}
foreach (['data://foo,', 'data://foo=bar,', 'data://;charset=UTF-8,Hello', 'data:;base64,#Zm9vYmFyIGZvb2Jhcg==', 'data:;base64,Zm9vYmFyIGZvb2Jhc=', 'data:;base64,Zm9v=YmFy'] as $u) {
  var_dump(@file_get_contents($u));
}
?>
--EXPECT--
"data:,a+b%20c%2" => "a b c%2" {"base64":false}
"data:text\/plain;BASE64,SGk=" => false fopen(data:text/plain;BASE64,SGk=): Failed to open stream: rfc2397: illegal parameter
"data:text\/plain;base64,SGk" => "Hi" {"mediatype":"text\/plain","base64":true}
"data:text\/plain;base64,S Gk=" => "Hi" {"mediatype":"text\/plain","base64":true}
"data:text\/plain;a=1;mediatype=x;a=2,z" => "z" {"mediatype":"text\/plain","a":"2","base64":false}
"data:text\/plain;a=1;base64;b=2,SGk=" => false fopen(data:text/plain;a=1;base64;b=2,SGk=): Failed to open stream: rfc2397: illegal parameter
"data:;base64,SGk=" => "Hi" {"base64":true}
"data:\/\/text\/plain;a,z" => false fopen(data://text/plain;a,z): Failed to open stream: rfc2397: illegal parameter
"data:text\/plain;=v,z" => "z" {"mediatype":"text\/plain","":"v","base64":false}
"data:a\/b\/c;x=;y==,z" => "z" {"mediatype":"a\/b\/c","x":"","y":"=","base64":false}
"data:text\/plain;base64,SGk=\n" => "Hi" {"mediatype":"text\/plain","base64":true}
"data:\/,slash" => "slash" {"mediatype":"\/","base64":false}
"data:;,x" => false fopen(data:;,x): Failed to open stream: rfc2397: illegal media type
bool(false)
bool(false)
bool(false)
bool(false)
bool(false)
bool(false)
