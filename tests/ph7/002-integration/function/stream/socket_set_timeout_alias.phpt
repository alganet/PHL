--TEST--
socket_set_timeout() is the alias of stream_set_timeout()
--FILE--
<?php
// socket_set_timeout() is php's alias of stream_set_timeout(), kept from the days
// sockets had an API of their own.
$srv = stream_socket_server('tcp://127.0.0.1:0', $no, $str);
$name = stream_socket_get_name($srv, false);
$c = stream_socket_client("tcp://$name", $no, $str, 5);
var_dump(socket_set_timeout($c, 0, 200000));

var_dump(fread($c, 10));
$meta = stream_get_meta_data($c);
var_dump($meta["timed_out"]);
$f = fopen('php://memory', 'r');
var_dump(socket_set_timeout($f, 1));
try { socket_set_timeout('nope', 1); } catch (TypeError $e) { echo $e->getMessage(), "\n"; }
$r = new ReflectionFunction('socket_set_timeout');
echo $r->getExtensionName(), ' ', $r->getNumberOfParameters(), ' ', $r->getNumberOfRequiredParameters(), "\n";
--EXPECT--
bool(true)
bool(false)
bool(true)
bool(false)
socket_set_timeout(): Argument #1 ($stream) must be of type resource, string given
standard 3 2
