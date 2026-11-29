/*
 *  MicroEmulator
 *  Copyright (C) 2001-2005 Bartek Teodorczyk <barteo@barteo.net>
 *  Copyright (C) 2018 Nikita Shakarun
 *
 *  It is licensed under the following two licenses as alternatives:
 *    1. GNU Lesser General Public License (the "LGPL") version 2.1 or any newer version
 *    2. Apache License (the "AL") Version 2.0
 *
 *  You may not use this file except in compliance with at least one of
 *  the above two licenses.
 *
 *  You may obtain a copy of the LGPL at
 *      http://www.gnu.org/licenses/old-licenses/lgpl-2.1.txt
 *
 *  You may obtain a copy of the AL at
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the LGPL or the AL for the specific language governing permissions and
 *  limitations.
 */
package javax.microedition.rms.impl;



import java.io.DataInputStream;
import java.io.DataOutputStream;
import java.io.IOException;
import java.util.HashMap;
import java.util.Vector;

import javax.microedition.rms.InvalidRecordIDException;
import javax.microedition.rms.RecordComparator;
import javax.microedition.rms.RecordEnumeration;
import javax.microedition.rms.RecordFilter;
import javax.microedition.rms.RecordListener;
import javax.microedition.rms.RecordStore;
import javax.microedition.rms.RecordStoreException;
import javax.microedition.rms.RecordStoreFullException;
import javax.microedition.rms.RecordStoreNotOpenException;

public class RecordStoreImpl extends RecordStore {
	private static final String TAG = RecordStoreImpl.class.getName();

	static final class CacheSnapshot {
		final String recordStoreName;
		final int lastRecordId;
		final int version;
		final long lastModified;
		final HashMap<Integer, byte[]> records;
		final long bytes;
		CacheSnapshot(String name, int lastId, int version, long modified,
					  HashMap<Integer, byte[]> records, long bytes) {
			this.recordStoreName=name; this.lastRecordId=lastId; this.version=version;
			this.lastModified=modified; this.records=records; this.bytes=bytes;
		}
		void clear() { records.clear(); }
	}

	private static final byte[] fileIdentifier = "MIDRMS".getBytes();
	private static final byte versionMajor = 0x03;
	private static final byte versionMinor = 0x00;

	final Object recordsLock = new Object();
	HashMap<Integer, byte[]> records;

	private final RecordStoreManager recordStoreManager;
	private final Vector<RecordListener> recordListeners = new Vector<>();

	private int lastRecordId = 0;
	private String recordStoreName;
	private int version = 0;
	private long lastModified = 0;
	private int openCount = 0;
	private volatile boolean open;
	private volatile boolean persistenceFailed;
	boolean hasPersistenceFailure() { return persistenceFailed; }
	void notePersistenceFailure() { persistenceFailed = true; }
	private void checkWritable() throws RecordStoreException {
		if (!open) throw new RecordStoreNotOpenException();
		if (persistenceFailed) throw new RecordStoreException("RMS write failed; close and reopen store");
	}

	RecordStoreImpl(RecordStoreManager recordStoreManager, String recordStoreName) {
		this.recordStoreManager = recordStoreManager;
		this.records = new HashMap<>();
		if (recordStoreName.length() <= 32) {
			this.recordStoreName = recordStoreName;
		} else {
			this.recordStoreName = recordStoreName.substring(0, 32);
		}
		this.open = false;
	}

	RecordStoreImpl(RecordStoreManager recordStoreManager) {
		this.recordStoreManager = recordStoreManager;
		this.records = new HashMap<>();
	}

	RecordStoreImpl(RecordStoreManager recordStoreManager, CacheSnapshot snapshot) {
		this.recordStoreManager = recordStoreManager;
		this.recordStoreName = snapshot.recordStoreName;
		this.lastRecordId = snapshot.lastRecordId;
		this.version = snapshot.version;
		this.lastModified = snapshot.lastModified;
		// The cache entry was removed under the manager lock. Adopt its map;
		// no closed handle retains access to this map.
		this.records = snapshot.records;
	}

	void readHeader(DataInputStream dis) throws IOException {
		for (byte aFileIdentifier : fileIdentifier) {
			if (dis.read() != aFileIdentifier) {
				throw new IOException();
			}
		}
		dis.readByte(); // Major version number
		dis.readByte(); // Minor version number
		dis.readByte(); // Encrypted flag

		recordStoreName = dis.readUTF();
		lastModified = dis.readLong();
		version = dis.readInt();
		dis.readInt(); // TODO AuthMode
		dis.readByte(); // TODO Writable
		dis.readInt();
		if (dis.available() >= 4)
			lastRecordId = dis.readInt();
		if (lastRecordId < 0) throw new IOException("Invalid RMS header record ID");
	}

	void readRecord(DataInputStream dis, int expectedId, long fileSize) throws IOException {
		int recordId = dis.readInt();
		dis.readInt(); // TODO Tag
		int size = dis.readInt();
		// Match the existing 1 MiB write limit; reject broken lengths before
		// allocation. Never accept a record from another file or store.
		if (recordId <= 0 || recordId != expectedId || size < 0 ||
				size > 1024 * 1024 || fileSize != 12L + size)
			throw new IOException("Invalid RMS record");
		byte[] data = new byte[size];
		dis.readFully(data, 0, data.length);
		if (recordId > lastRecordId) lastRecordId = recordId;
		this.records.put(recordId, data);
	}

	void writeHeader(DataOutputStream dos) throws IOException {
		dos.write(fileIdentifier);
		dos.write(versionMajor);
		dos.write(versionMinor);
		dos.write(0); // Encrypted flag

		dos.writeUTF(recordStoreName);
		dos.writeLong(lastModified);
		dos.writeInt(version);
		dos.writeInt(0); // TODO AuthMode
		dos.writeByte(0); // TODO Writable
		dos.writeInt(records.size());
		dos.writeInt(lastRecordId);
	}

	void writeRecord(DataOutputStream dos, int recordId) throws IOException {
		dos.writeInt(recordId);
		dos.writeInt(0); // TODO Tag
		try {
			byte[] data = getRecord(recordId);
			if (data == null) {
				dos.writeInt(0);
			} else {
				dos.writeInt(data.length);
				dos.write(data);
			}
		} catch (RecordStoreException e) {
			throw new IOException();
		}
	}

	boolean isOpen() {
		return open; // volatile; no monitor needed for this query
	}

	String getRecordStoreName() {
		return recordStoreName;
	}

	CacheSnapshot detachCacheSnapshot() {
		synchronized (recordsLock) {
			long total = 0;
			for (byte[] data : records.values()) if (data != null) total += data.length;
			HashMap<Integer, byte[]> cached = records;
			records = new HashMap<>();
			return new CacheSnapshot(recordStoreName, lastRecordId, version, lastModified, cached, total);
		}
	}

	void clearCachedRecords() {
		synchronized (recordsLock) { records.clear(); }
	}

	void setOpen() {
		synchronized (recordsLock) {
			openCount++;
			this.open = true;
		}
	}

	@Override
	public void closeRecordStore() throws RecordStoreException {
		if (recordStoreManager instanceof AndroidRecordStoreManager) {
			((AndroidRecordStoreManager) recordStoreManager).closeStore(this);
		} else if (closeHandle()) {
			clearCachedRecords();
		}
	}

	// Manager serializes the final close and snapshot publication with open.
	boolean closeHandle() throws RecordStoreException {
		synchronized (recordsLock) {
			if (!open) {
				throw new RecordStoreNotOpenException();
			}

			if (--openCount > 0) {
				return false;
			}

			synchronized (recordListeners) {
				open = false;
				recordListeners.removeAllElements();
			}
		}
		return true;
	}

	@Override
	public String getName() throws RecordStoreNotOpenException {
		if (!open) {
			throw new RecordStoreNotOpenException();
		}

		return recordStoreName;
	}

	@Override
	public int getVersion() throws RecordStoreNotOpenException {
		if (!open) {
			throw new RecordStoreNotOpenException();
		}

		synchronized (recordsLock) {
			return version;
		}
	}

	@Override
	public int getNumRecords() throws RecordStoreNotOpenException {
		if (!open) {
			throw new RecordStoreNotOpenException();
		}

		synchronized (recordsLock) { return records.size(); }
	}

	@Override
	public int getSize() throws RecordStoreNotOpenException {
		if (!open) {
			throw new RecordStoreNotOpenException();
		}

		// TODO include size overhead such as the data structures used to hold the state of the record store

		int result = 0;
		synchronized (recordsLock) {
			for (byte[] data : records.values()) {
				if (data != null) {
					result += data.length;
				}
			}
		}
		return result;
	}

	@Override
	public int getSizeAvailable() throws RecordStoreNotOpenException {
		if (!open) {
			throw new RecordStoreNotOpenException();
		}

		return recordStoreManager.getSizeAvailable(this);
	}

	@Override
	public long getLastModified() throws RecordStoreNotOpenException {
		if (!open) {
			throw new RecordStoreNotOpenException();
		}

		synchronized (recordsLock) {
			return lastModified;
		}
	}

	@Override
	public void addRecordListener(RecordListener listener) {
		synchronized (recordListeners) {
			if (open && !recordListeners.contains(listener)) {
				recordListeners.addElement(listener);
			}
		}
	}

	@Override
	public void removeRecordListener(RecordListener listener) {
		recordListeners.removeElement(listener);
	}

	@Override
	public int getNextRecordID() throws RecordStoreException {
		if (!open) {
			throw new RecordStoreNotOpenException();
		}

		synchronized (recordsLock) {
			checkWritable();
			if (lastRecordId == Integer.MAX_VALUE) throw new RecordStoreFullException();
			return lastRecordId + 1;
		}
	}

	@Override
	public int addRecord(byte[] data, int offset, int numBytes) throws RecordStoreException {
		if (!open) {
			throw new RecordStoreNotOpenException();
		}
		if (data == null && numBytes > 0) {
			throw new NullPointerException();
		}
		if (numBytes > recordStoreManager.getSizeAvailable(this)) {
			throw new RecordStoreFullException();
		}

		byte[] recordData = new byte[numBytes];
		if (data != null) {
			System.arraycopy(data, offset, recordData, 0, numBytes);
		}

		int nextRecordID;
		// Same lock order as open/close/cache publication: manager -> records.
		// Reserve the ID and persist as one operation, so close/reopen cannot
		// detach a record map while a writer still owns it.
		synchronized (recordStoreManager) {
			synchronized (recordsLock) {
				checkWritable();
				if (lastRecordId == Integer.MAX_VALUE) throw new RecordStoreFullException();
				nextRecordID = lastRecordId + 1;
				records.put(nextRecordID, recordData);
				version++;
				lastModified = System.currentTimeMillis();
				lastRecordId = nextRecordID;
				// Keep readers from seeing bytes before the disk operation returns.
				recordStoreManager.saveRecord(this, nextRecordID);
			}
		}

		fireRecordListener(ExtendedRecordListener.RECORD_ADD, nextRecordID);

		return nextRecordID;
	}

	@Override
	public void deleteRecord(int recordId) throws RecordStoreException {
		if (!open) {
			throw new RecordStoreNotOpenException();
		}

		synchronized (recordStoreManager) {
			synchronized (recordsLock) {
				checkWritable();
				if (records.remove(recordId) == null) {
					throw new InvalidRecordIDException();
				}
				version++;
				lastModified = System.currentTimeMillis();
				// Keep readers from seeing bytes before the disk operation returns.
				recordStoreManager.deleteRecord(this, recordId);
			}
		}

		fireRecordListener(ExtendedRecordListener.RECORD_DELETE, recordId);
	}

	@Override
	public int getRecordSize(int recordId) throws RecordStoreException {
		if (!open) {
			throw new RecordStoreNotOpenException();
		}

		synchronized (recordsLock) {
			checkWritable();
			byte[] data = records.get(recordId);
			if (data == null) {
				throw new InvalidRecordIDException();
			}

			return data.length;
		}
	}

	@Override
	public int getRecord(int recordId, byte[] buffer, int offset) throws RecordStoreException {
		if (!open) {
			throw new RecordStoreNotOpenException();
		}
		int recordSize;
		synchronized (recordsLock) {
			checkWritable();
			byte[] data = records.get(recordId);
			if (data == null) {
				throw new InvalidRecordIDException();
			}
			recordSize = data.length;
			System.arraycopy(data, 0, buffer, offset, recordSize);
		}

		return recordSize;
	}

	@Override
	public byte[] getRecord(int recordId) throws RecordStoreException {
		if (!open) {
			throw new RecordStoreNotOpenException();
		}

		synchronized (recordsLock) {
			checkWritable();
			byte[] data = records.get(recordId);
			if (data == null) {
				throw new InvalidRecordIDException();
			}
			return data.length < 1 ? null : data.clone();
		}
	}

	@Override
	public void setRecord(int recordId, byte[] newData, int offset, int numBytes)
			throws RecordStoreException {
		if (!open) {
			throw new RecordStoreNotOpenException();
		}

		// FIXME fixit
		if (numBytes > recordStoreManager.getSizeAvailable(this)) {
			throw new RecordStoreFullException();
		}

		byte[] recordData = new byte[numBytes];
		if (newData != null) System.arraycopy(newData, offset, recordData, 0, numBytes);
		else if (numBytes != 0) throw new NullPointerException();

		synchronized (recordStoreManager) {
			synchronized (recordsLock) {
				checkWritable();
				if (!records.containsKey(recordId)) {
					throw new InvalidRecordIDException();
				}
				records.put(recordId, recordData);
				version++;
				lastModified = System.currentTimeMillis();
				// Keep readers from seeing bytes before the disk operation returns.
				recordStoreManager.saveRecord(this, recordId);
			}
		}

		fireRecordListener(ExtendedRecordListener.RECORD_CHANGE, recordId);
	}

	@Override
	public RecordEnumeration enumerateRecords(RecordFilter filter,
											  RecordComparator comparator,
											  boolean keepUpdated)
			throws RecordStoreNotOpenException {
		if (!open) {
			throw new RecordStoreNotOpenException();
		}

		return new RecordEnumerationImpl(this, filter, comparator, keepUpdated);
	}

	private void fireRecordListener(int type, int recordId) {
		RecordListener[] listeners;
		synchronized (recordListeners) {
			if (recordListeners.isEmpty()) return;
			listeners = new RecordListener[recordListeners.size()];
			recordListeners.copyInto(listeners);
		}
		long timestamp = System.currentTimeMillis();

		{
			for (RecordListener l : listeners) {
				if (l instanceof ExtendedRecordListener) {
					((ExtendedRecordListener) l).recordEvent(type, timestamp, this, recordId);
				} else {
					switch (type) {
						case ExtendedRecordListener.RECORD_ADD:
							l.recordAdded(this, recordId);
							break;
						case ExtendedRecordListener.RECORD_CHANGE:
							l.recordChanged(this, recordId);
							break;
						case ExtendedRecordListener.RECORD_DELETE:
							l.recordDeleted(this, recordId);
					}
				}
			}
		}
	}
}
