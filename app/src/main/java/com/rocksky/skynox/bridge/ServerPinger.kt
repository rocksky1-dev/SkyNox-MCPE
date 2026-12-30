package com.rocksky.skynox.bridge

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.net.SocketTimeoutException
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** Result of a Bedrock RakNet "unconnected ping" (packet 0x01 -> 0x1C). */
data class ServerPingResult(
    val ok: Boolean,
    val latencyMs: Long = -1,
    val motd: String = "",
    val worldName: String = "",
    val version: String = "",
    val protocol: Int = 0,
    val online: Int = -1,
    val max: Int = -1,
    val gameMode: String = "",
    val error: String = ""
)

/**
 * Real Bedrock Edition server list ping using the RakNet unconnected ping/pong exchange.
 * Works with any Bedrock server (default UDP port 19132). No external library required.
 */
object ServerPinger {
    private val MAGIC = byteArrayOf(
        0x00, 0xFF.toByte(), 0xFF.toByte(), 0x00, 0xFE.toByte(), 0xFE.toByte(), 0xFE.toByte(), 0xFE.toByte(),
        0xFD.toByte(), 0xFD.toByte(), 0xFD.toByte(), 0xFD.toByte(), 0x12, 0x34, 0x56, 0x78
    )

    /** Splits "host", "host:port" or "[ipv6]:port" into host + port (default 19132). */
    fun parseAddress(input: String, defaultPort: Int = 19132): Pair<String, Int> {
        val s = input.trim()
        if (s.isEmpty()) return "" to defaultPort
        if (s.startsWith("[")) {
            val end = s.indexOf(']')
            if (end > 1) {
                val host = s.substring(1, end)
                val rest = s.substring(end + 1)
                val port = if (rest.startsWith(":")) rest.substring(1).toIntOrNull() ?: defaultPort else defaultPort
                return host to port.coerceIn(1, 65535)
            }
        }
        val colon = s.lastIndexOf(':')
        if (colon > 0 && s.indexOf(':') == colon) {
            val port = s.substring(colon + 1).toIntOrNull()
            if (port != null) return s.substring(0, colon) to port.coerceIn(1, 65535)
        }
        return s to defaultPort
    }

    suspend fun ping(address: String, timeoutMs: Int = 2500): ServerPingResult = withContext(Dispatchers.IO) {
        val (host, port) = parseAddress(address)
        if (host.isEmpty()) return@withContext ServerPingResult(ok = false, error = "Enter a server address")
        var socket: DatagramSocket? = null
        try {
            val target = InetAddress.getByName(host)
            socket = DatagramSocket()
            socket.soTimeout = timeoutMs
            val request = buildRequest()
            val startNs = System.nanoTime()
            socket.send(DatagramPacket(request, request.size, target, port))

            val buf = ByteArray(4096)
            val deadline = System.currentTimeMillis() + timeoutMs
            var pong: ByteArray? = null
            while (System.currentTimeMillis() < deadline) {
                val packet = DatagramPacket(buf, buf.size)
                try {
                    socket.receive(packet)
                } catch (_: SocketTimeoutException) {
                    break
                }
                val data = packet.data.copyOfRange(packet.offset, packet.offset + packet.length)
                if (data.isNotEmpty() && (data[0].toInt() and 0xFF) == 0x1C) {
                    pong = data
                    break
                }
            }
            val latency = (System.nanoTime() - startNs) / 1_000_000L
            if (pong == null) {
                return@withContext ServerPingResult(ok = false, error = "No Bedrock pong received (server offline, wrong port or not a Bedrock server)")
            }
            parsePong(pong, latency)
        } catch (e: java.net.UnknownHostException) {
            ServerPingResult(ok = false, error = "Unknown host: $host")
        } catch (e: java.net.PortUnreachableException) {
            ServerPingResult(ok = false, error = "Port unreachable")
        } catch (e: Throwable) {
            ServerPingResult(ok = false, error = e.message ?: e.javaClass.simpleName)
        } finally {
            try {
                socket?.close()
            } catch (_: Throwable) {
            }
        }
    }

    private fun buildRequest(): ByteArray {
        val guid = java.util.Random().nextLong()
        val bb = ByteBuffer.allocate(1 + 8 + 16 + 8).order(ByteOrder.BIG_ENDIAN)
        bb.put(0x01)
        bb.putLong(System.currentTimeMillis())
        bb.put(MAGIC)
        bb.putLong(guid)
        return bb.array()
    }

    /** Parses an unconnected pong: 0x1C | time(8) | guid(8) | magic(16) | motd | [world] ... */
    fun parsePong(data: ByteArray, latencyMs: Long): ServerPingResult {
        if (data.size < 35) return ServerPingResult(ok = false, error = "Pong too short")
        var offset = 1 + 8 + 8
        for (i in MAGIC.indices) {
            if (data[offset + i] != MAGIC[i]) return ServerPingResult(ok = false, error = "Invalid RakNet magic in pong")
        }
        offset += MAGIC.size
        val motd = readString(data, offset)
            ?: return ServerPingResult(ok = false, error = "Malformed MOTD string")
        val parts = motd.split(';')
        if (parts.size >= 6 && (parts[0] == "MCPE" || parts[0] == "MCEE")) {
            return ServerPingResult(
                ok = true,
                latencyMs = latencyMs,
                motd = parts.getOrElse(1) { "" },
                worldName = parts.getOrElse(7) { "" },
                version = parts.getOrElse(3) { "" },
                protocol = parts.getOrElse(2) { "0" }.toIntOrNull() ?: 0,
                online = parts.getOrElse(4) { "-1" }.toIntOrNull() ?: -1,
                max = parts.getOrElse(5) { "-1" }.toIntOrNull() ?: -1,
                gameMode = parts.getOrElse(8) { "" }
            )
        }
        // Fallback for servers that send two separate strings: MOTD then level name.
        val world = readString(data, offset + 2 + motd.toByteArray(Charsets.UTF_8).size).orEmpty()
        return ServerPingResult(ok = true, latencyMs = latencyMs, motd = motd, worldName = world)
    }

    private fun readString(data: ByteArray, offset: Int): String? {
        if (offset + 2 > data.size) return null
        val len = ((data[offset].toInt() and 0xFF) shl 8) or (data[offset + 1].toInt() and 0xFF)
        if (offset + 2 + len > data.size) return null
        return String(data, offset + 2, len, Charsets.UTF_8)
    }
}
