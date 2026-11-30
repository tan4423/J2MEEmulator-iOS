/*
 * Copyright (c) 2003, 2006, Oracle and/or its affiliates. All rights reserved.
 * DO NOT ALTER OR REMOVE COPYRIGHT NOTICES OR THIS FILE HEADER.
 *
 * This code is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License version 2 only, as
 * published by the Free Software Foundation.  Oracle designates this
 * particular file as subject to the "Classpath" exception as provided
 * by Oracle in the LICENSE file that accompanied this code.
 *
 * This code is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License
 * version 2 for more details (a copy is included in the LICENSE file that
 * accompanied this code).
 *
 * You should have received a copy of the GNU General Public License version
 * 2 along with this work; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301 USA.
 *
 * Please contact Oracle, 500 Oracle Parkway, Redwood Shores, CA 94065 USA
 * or visit www.oracle.com if you need additional information or have any
 * questions.
 */


package org.mini.net.socket;

import com.sun.cldc.io.ConnectionBaseInterface;
import org.mini.net.SocketNative;

import javax.microedition.io.Connection;
import javax.microedition.io.Connector;
import javax.microedition.io.SocketConnection;
import java.io.*;
import java.net.SocketTimeoutException;

/**
 * Connection to the J2ME socket API.
 *
 * @version 1.0 1/16/2000
 */
public class Protocol implements ConnectionBaseInterface, SocketConnection {

    /**
     * Socket object used by native code
     */
    volatile byte[] handle;
    boolean jarboxOutgoing;

    /**
     * Access mode
     */
    private int mode;

    /**
     * Open count
     */
    int opens = 0;

    /**
     * Connection open flag
     */
    private boolean copen = false;

    /**
     * Input stream open flag
     */
    protected boolean isopen = false;

    /**
     * Output stream open flag
     */
    protected boolean osopen = false;

    /**
     * Open the connection
     */
    public void open(String name, int mode, boolean timeouts)
            throws IOException {
        throw new RuntimeException( /* #ifdef VERBOSE_EXCEPTIONS */ /// skipped                   "Should not be called"
                /* #endif */);
    }

    /**
     * Open the connection
     *
     * @param name     the target for the connection. It must be in this format:
     *                 "//<name or IP number>:<port number>"
     * @param mode     read/write mode of the connection (currently ignored).
     * @param timeouts A flag to indicate that the called wants timeout
     *                 exceptions (currently ignored).
     */
    public Connection openPrim(String name, int mode, boolean timeouts)
            throws IOException {
        if (!name.startsWith("//")) {
            throw new IOException( /* #ifdef VERBOSE_EXCEPTIONS */ /// skipped                       "bad socket connection name: " + name
                    /* #endif */);
        }
        int i = name.indexOf(':');
        if (i < 0) {
            throw new IOException( /* #ifdef VERBOSE_EXCEPTIONS */ /// skipped                       "bad socket connection name: port missing"
                    /* #endif */);
        }
        String hostname = name.substring(2, i);
        int port;
        try {
            port = Integer.parseInt(name.substring(i + 1));
        } catch (NumberFormatException e) {
            throw new IOException( /* #ifdef VERBOSE_EXCEPTIONS */ /// skipped                       "bad socket connection name: bad port"
                    /* #endif */);
        }
        // cstring is always NUL terminated (note the extra byte allocated).
        // This avoids awkward char array manipulation in C code.
        byte cstring[] = new byte[hostname.length() + 1];
        for (int n = 0; n < hostname.length(); n++) {
            cstring[n] = (byte) (hostname.charAt(n));
        }
        if ((this.handle = SocketNative.open0()) == null) {

            throw new IOException( /* #ifdef VERBOSE_EXCEPTIONS */ /// skipped                       "connection failed: error = " + errorCode
                    /* #endif */);
        }
        if (SocketNative.connect0(handle, cstring, SocketNative.toCStyle(port + ""), SocketNative.NET_PROTO_TCP) < 0) {
            SocketNative.close0(handle);
            handle = null;
            throw new IOException("Socket connect error");
        }
        opens++;
        copen = true;
        this.mode = mode;
        jarboxOutgoing = true;
        return this;
    }

    /**
     * Open the connection
     *
     * @param handle an already formed socket handle
     *               <p>
     *               This function is only used by com.sun.cldc.io.j2me.socketserver;
     */
    public void open(byte[] handle, int mode) throws IOException {
        this.handle = handle;
        jarboxOutgoing = false;
        opens++;
        copen = true;
        this.mode = mode;
    }

    /**
     * Ensure connection is open
     */
    void ensureOpen() throws IOException {
        if (!copen) {
            throw new IOException( /* #ifdef VERBOSE_EXCEPTIONS */ /// skipped                       "Connection closed"
                    /* #endif */);
        }
    }

    /**
     * Returns an input stream for this socket.
     *
     * @return an input stream for reading bytes from this socket.
     * @throws IOException if an I/O error occurs when creating the input
     *                     stream.
     */
    synchronized public InputStream openInputStream() throws IOException {
        ensureOpen();
        if ((mode & Connector.READ) == 0) {
            throw new IOException( /* #ifdef VERBOSE_EXCEPTIONS */ /// skipped                       "Connection not open for reading"
                    /* #endif */);
        }
        if (isopen) {
            throw new IOException( /* #ifdef VERBOSE_EXCEPTIONS */ /// skipped                       "Input stream already opened"
                    /* #endif */);
        }
        isopen = true;
        InputStream in = new PrivateInputStream(this);
        opens++;
        return in;
    }

    /**
     * Returns an output stream for this socket.
     *
     * @return an output stream for writing bytes to this socket.
     * @throws IOException if an I/O error occurs when creating the output
     *                     stream.
     */
    synchronized public OutputStream openOutputStream() throws IOException {
        ensureOpen();
        if ((mode & Connector.WRITE) == 0) {
            throw new IOException( /* #ifdef VERBOSE_EXCEPTIONS */ /// skipped                       "Connection not open for writing"
                    /* #endif */);
        }
        if (osopen) {
            throw new IOException( /* #ifdef VERBOSE_EXCEPTIONS */ /// skipped                       "Output stream already opened"
                    /* #endif */);
        }
        osopen = true;
        OutputStream os = new PrivateOutputStream(this);
        opens++;
        return os;
    }

    /**
     * Close the connection.
     *
     * @throws IOException if an I/O error occurs when closing the
     *                     connection.
     */
    synchronized public void close() throws IOException {
        if (copen) {
            copen = false;
            realClose();
        }
    }

    /**
     * Close the connection.
     *
     * @throws IOException if an I/O error occurs.
     */
    synchronized void realClose() throws IOException {
        if (--opens == 0) {
            SocketNative.close0(this.handle);
        }
    }

    /**
     * Open and return a data input stream for a connection.
     *
     * @return An input stream
     * @throws IOException If an I/O error occurs
     */
    public DataInputStream openDataInputStream() throws IOException {
        return new DataInputStream(openInputStream());
    }

    /**
     * Open and return a data output stream for a connection.
     *
     * @return An input stream
     * @throws IOException If an I/O error occurs
     */
    public DataOutputStream openDataOutputStream() throws IOException {
        return new DataOutputStream(openOutputStream());
    }

    /*
     * A note about readByte()
     *
     * This function will return an unsigned byte, or -1.
     * -1 means that EOF was reached.
     */
    @Override
    public int write(byte[] b, int off, int len) throws IOException {
        int w = SocketNative.write(handle, b, off, len);
        return w;
    }

    @Override
    public int read(byte[] b, int off, int len) throws IOException {
        int r = SocketNative.read(handle, b, off, len);
        return r;
    }

    //    @Override
//    public int available() throws IOException {
//        return available0(handle);
//    }
    volatile boolean nonBlock = false;

    public void setOption(int type, int val, int val2) {
        int rc = SocketNative.setOption0(handle, type, val, val2);
        if (rc == 0 && type == SocketNative.SO_NONBLOCK)
            nonBlock = val == SocketNative.VAL_NON_BLOCK;
    }


    public String getLocalAddress() {
        String s = SocketNative.getSockAddr(handle, 0);
        if (s != null) {
            int index = s.indexOf(':');
            if (index >= 0) {
                return s.substring(0, index);
            }
        }
        return "";
    }

    public int getLocalPort() {
        String s = SocketNative.getSockAddr(handle, 1);
        if (s != null) {
            int index = s.indexOf(':');
            if (index >= 0) {

                return Integer.parseInt(s.substring(index + 1));
            }
        }
        return -1;
    }

    public String getAddress() {
        String s = SocketNative.getSockAddr(handle, 1);
        if (s != null) {
            int index = s.indexOf(':');
            if (index >= 0) {
                return s.substring(0, index);
            }
        }
        return "";
    }

    public int getPort() {
        String s = SocketNative.getSockAddr(handle, 0);
        if (s != null) {
            int index = s.indexOf(':');
            if (index >= 0) {

                return Integer.parseInt(s.substring(index + 1));
            }
        }
        return -1;
    }

    public byte[] getHandle() {
        return handle;
    }

    public void setSocketOption(byte option, int value) {
        switch (option) {
            case DELAY: {
                // MIDP DELAY=0 means TCP_NODELAY enabled.
                SocketNative.setOption0(handle, 7, value == 0 ? 1 : 0, 0);
                break;
            }
            case KEEPALIVE: {
                SocketNative.setOption0(handle, SocketNative.SO_KEEPALIVE, value, 0);
                break;
            }
            case LINGER: {
                SocketNative.setOption0(handle, SocketNative.SO_LINGER, value, 0);
                break;
            }
            case SNDBUF: {
                SocketNative.setOption0(handle, SocketNative.SO_SNDBUF, value, 0);
                break;
            }
            case RCVBUF: {
                SocketNative.setOption0(handle, SocketNative.SO_RCVBUF, value, 0);
                break;
            }
            case TIMEOUT: {
                SocketNative.setOption0(handle, SocketNative.SO_TIMEOUT, value, 0);
                break;
            }
            case NONBLOCK: {
                setOption(SocketNative.SO_NONBLOCK, value, 0);
                break;
            }
        }
    }

    /**
     * get current value
     *
     * @param option
     */
    public int getSocketOption(byte option) {
        switch (option) {
            case DELAY: {
                int value = SocketNative.getOption0(handle, 7);
                return value < 0 ? value : (value == 0 ? 1 : 0);
            }
            case KEEPALIVE: {
                return SocketNative.getOption0(handle, SocketNative.SO_KEEPALIVE);
            }
            case LINGER: {
                return SocketNative.getOption0(handle, SocketNative.SO_LINGER);
            }
            case SNDBUF: {
                return SocketNative.getOption0(handle, SocketNative.SO_SNDBUF);
            }
            case RCVBUF: {
                return SocketNative.getOption0(handle, SocketNative.SO_RCVBUF);
            }
            case TIMEOUT: {
                return SocketNative.getOption0(handle, SocketNative.SO_TIMEOUT);
            }
            case NONBLOCK: {
                return SocketNative.getOption0(handle, SocketNative.SO_NONBLOCK);
            }
        }
        return 0;
    }

}

/**
 * Input stream for the connection
 */
class PrivateInputStream extends InputStream {

    /**
     * Pointer to the connection
     */
    private volatile Protocol parent;
    private static final int CACHE_SIZE = 512;
    private byte[] cache;
    private int cursor;
    private volatile int pending;

    private int readOnce(Protocol p, byte[] b, int off, int len) throws IOException {
        int n = SocketNative.read(p.handle, b, off, len);
        // SocketNative.read maps native timeout to zero; it is not EOF.
        if (n == -2 || n == 0) throw new SocketTimeoutException();
        if (n < 0) { eof = true; return -1; }
        if (n > len) throw new IOException("invalid socket read count");
        return n;
    }
    private int refill(Protocol p) throws IOException {
        if (cache == null) cache = new byte[CACHE_SIZE];
        int n = readOnce(p, cache, 0, CACHE_SIZE);
        if (n > 0) { cursor = 0; pending = n; }
        return n;
    }

    /**
     * End of file flag
     */
    boolean eof = false;

    /**
     * Constructor
     *
     * @throws IOException if an I/O error occurs.
     */
    /* public */ PrivateInputStream(Protocol parent) throws IOException {
        this.parent = parent;
    }

    /**
     * Check the stream is open
     *
     * @throws IOException if it is not.
     */
    void ensureOpen() throws IOException {
        if (parent == null) {
            throw new IOException( /* #ifdef VERBOSE_EXCEPTIONS */ /// skipped                       "Stream closed"
                    /* #endif */);
        }
    }

    /**
     * Reads the next byte of data from the input stream.
     * <p>
     * Polling the native code is done here to allow for simple asynchronous
     * native code to be written. Not all implementations work this way (they
     * block in the native code) but the same Java code works for both.
     *
     * @return the next byte of data, or <code>-1</code> if the end of the
     * stream is reached.
     * @throws IOException if an I/O error occurs.
     */
    synchronized public int read() throws IOException {
        int res;
        ensureOpen();
        if (eof) {
            return -1;
        }
        Protocol p = parent;
        if (p == null) throw new IOException("Stream closed");
        if (pending > 0 || (p.jarboxOutgoing && !p.nonBlock)) {
            if (pending == 0 && refill(p) < 0) return -1;
            int value = cache[cursor++] & 255;
            pending = pending - 1;
            return value;
        }
        res = SocketNative.readByte(p.handle);
        if (res == -1) {
            eof = true;
        } else if (res == -2) {
            throw new SocketTimeoutException();
        }
        if (parent == null) {
            throw new InterruptedIOException();
        }
        return res;
    }

    /**
     * Reads up to <code>len</code> bytes of data from the input stream into an
     * array of bytes.
     * <p>
     * Polling the native code is done here to allow for simple asynchronous
     * native code to be written. Not all implementations work this way (they
     * block in the native code) but the same Java code works for both.
     *
     * @param b   the buffer into which the data is read.
     * @param off the start offset in array <code>b</code> at which the data is
     *            written.
     * @param len the maximum number of bytes to read.
     * @return the total number of bytes read into the buffer, or
     * <code>-1</code> if there is no more data because the end of the stream
     * has been reached.
     * @throws IOException if an I/O error occurs.
     */
    synchronized public int read(byte b[], int off, int len)
            throws IOException {
        if (b == null) throw new NullPointerException();
        if (off < 0 || len < 0 || off > b.length || len > b.length - off)
            throw new IndexOutOfBoundsException();
        if (len == 0) return 0;
        ensureOpen();
        if (eof) return -1;
        Protocol p = parent;
        if (p == null) throw new IOException("Stream closed");
        if (pending > 0 || (p.jarboxOutgoing && !p.nonBlock)) {
            if (pending == 0) {
                if (len >= CACHE_SIZE) return readOnce(p,b,off,len);
                if (refill(p) < 0) return -1;
            }
            int count = len < pending ? len : pending;
            System.arraycopy(cache,cursor,b,off,count);
            cursor += count;
            pending = pending - count;
            return count;
        }

        int n = 0;
        while (n < len) {
            int count = SocketNative.read(p.handle, b, off + n, len - n);
            if (count == -2 || count == 0) {
                if (n > 0) return n;
                throw new SocketTimeoutException();
            }
            if (count < 0) {
                eof = true;
                if (n == 0) {
                    n = -1;
                }
                break;
            }
            n += count;
            if (n == len) {
                break;
            }
        }
        if (parent == null) {
            throw new InterruptedIOException();
        }
        return n;
    }

    /**
     * Returns the number of bytes that can be read (or skipped over) from this
     * input stream without blocking by the next caller of a method for this
     * input stream.
     *
     * @return the number of bytes that can be read from this input stream.
     * @throws IOException if an I/O error occurs.
     */
    public int available() throws IOException {
        Protocol p = parent;
        if (p == null) throw new IOException("Stream closed");
        int n = SocketNative.available0(p.handle), cached = pending;
        if (n < 0) throw new IOException("socket available failed");
        return n > Integer.MAX_VALUE - cached ? Integer.MAX_VALUE : n + cached;
    }

    /**
     * Close the stream.
     *
     * @throws IOException if an I/O error occurs
     */
    public void close() throws IOException {
        Protocol p = parent;
        if (p == null) return;
        synchronized (p) {
            if (parent != p) return;
            parent = null;
            p.isopen = false;
            p.realClose();
        }
    }
}

/**
 * Output stream for the connection
 */
class PrivateOutputStream extends OutputStream {

    /**
     * Pointer to the connection
     */
    private volatile Protocol parent;

    /**
     * Constructor
     *
     * @throws IOException if an I/O error occurs.
     */
    /* public */ PrivateOutputStream(Protocol parent) throws IOException {
        this.parent = parent;
    }

    /**
     * Check the stream is open
     *
     * @throws IOException if it is not.
     */
    void ensureOpen() throws IOException {
        if (parent == null) {
            throw new IOException( /* #ifdef VERBOSE_EXCEPTIONS */ /// skipped                       "Stream closed"
                    /* #endif */);
        }
    }

    /**
     * Writes the specified byte to this output stream.
     * <p>
     * Polling the native code is done here to allow for simple asynchronous
     * native code to be written. Not all implementations work this way (they
     * block in the native code) but the same Java code works for both.
     *
     * @param b the <code>byte</code>.
     * @throws IOException if an I/O error occurs. In particular, an
     *                     <code>IOException</code> may be thrown if the output stream has been
     *                     closed.
     */
    synchronized public void write(int b) throws IOException {
        Protocol p = parent;
        if (p == null) throw new IOException("Stream closed");
        int res = SocketNative.writeByte(p.handle, b);
        if (res == -2 || res == 0) throw new SocketTimeoutException();
        if (res != 1) throw new IOException("socket write error");
    }

    /**
     * Writes <code>len</code> bytes from the specified byte array starting at
     * offset <code>off</code> to this output stream.
     * <p>
     * Polling the native code is done here to allow for simple asynchronous
     * native code to be written. Not all implementations work this way (they
     * block in the native code) but the same Java code works for both.
     *
     * @param b   the data.
     * @param off the start offset in the data.
     * @param len the number of bytes to write.
     * @throws IOException if an I/O error occurs. In particular, an
     *                     <code>IOException</code> is thrown if the output stream is closed.
     */
    synchronized public void write(byte b[], int off, int len)
            throws IOException {
        if (b == null) throw new NullPointerException();
        if (off < 0 || len < 0 || off > b.length || len > b.length - off)
            throw new IndexOutOfBoundsException();
        if (len == 0) return;
        Protocol p = parent;
        if (p == null) throw new IOException("Stream closed");
        int n = 0;
        while (n < len) {
            if (parent != p) {
                InterruptedIOException error = new InterruptedIOException("Stream closed");
                error.bytesTransferred = n;
                throw error;
            }
            int w = SocketNative.write(p.handle, b, off + n, len - n);
            if (w == -2 || w == 0) {
                SocketTimeoutException error = new SocketTimeoutException();
                error.bytesTransferred = n;
                throw error;
            }
            if (w < 0 || w > len - n) throw new IOException("socket write error");
            n += w;
        }
    }

    /**
     * Close the stream.
     *
     * @throws IOException if an I/O error occurs
     */
    public void close() throws IOException {
        Protocol p = parent;
        if (p == null) return;
        synchronized (p) {
            if (parent != p) return;
            parent = null;
            p.osopen = false;
            p.realClose();
        }
    }

}
