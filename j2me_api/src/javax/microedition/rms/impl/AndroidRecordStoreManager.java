/*
 * MicroEmulator
 * Copyright (C) 2008 Bartek Teodorczyk <barteo@barteo.net>
 * Copyright (C) 2017-2018 Nikita Shakarun
 * <p>
 * It is licensed under the following two licenses as alternatives:
 * 1. GNU Lesser General Public License (the "LGPL") version 2.1 or any newer version
 * 2. Apache License (the "AL") Version 2.0
 * <p>
 * You may not use this file except in compliance with at least one of
 * the above two licenses.
 * <p>
 * You may obtain a copy of the LGPL at
 * http://www.gnu.org/licenses/old-licenses/lgpl-2.1.txt
 * <p>
 * You may obtain a copy of the AL at
 * http://www.apache.org/licenses/LICENSE-2.0
 * <p>
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the LGPL or the AL for the specific language governing permissions and
 * limitations.
 *
 * @version $Id$
 */
package javax.microedition.rms.impl;

import java.io.DataInputStream;
import java.io.DataOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.util.Map;
import java.util.Iterator;
import java.util.LinkedHashMap;
import java.util.concurrent.ConcurrentHashMap;

import javax.microedition.rms.InvalidRecordIDException;
import javax.microedition.rms.RecordStore;
import javax.microedition.rms.RecordStoreException;
import javax.microedition.rms.RecordStoreNotFoundException;

public class AndroidRecordStoreManager implements RecordStoreManager {
	private final static String RECORD_STORE_HEADER_SUFFIX = ".rsh";

	private final static String RECORD_STORE_RECORD_SUFFIX = ".rsr";

	private final static Object NULL_STORE = new Object();

	private Map<String, Object> recordStores = null;

	// Pin the owner root at the first RMS operation. A later mutable system
	// property must never redirect an already-open store or its warm cache.
	private File dataDir;

	private static final int MAX_CLOSED_STORES = 16;
	private static final long MAX_CLOSED_STORE_BYTES = 256 * 1024L;
	private static final long MAX_CLOSED_CACHE_BYTES = 1024 * 1024L;
	private final LinkedHashMap<String, RecordStoreImpl.CacheSnapshot> closedStoreCache =
			new LinkedHashMap<>(16, 0.75f, true);
	private long closedStoreCacheBytes;

	synchronized void closeStore(RecordStoreImpl store) throws RecordStoreException {
		if (store.closeHandle()) cacheClosedStore(store);
	}

	private void cacheClosedStore(RecordStoreImpl store) {
		String name = store.getRecordStoreName();
		if (store.isOpen()) return;
		if (store.hasPersistenceFailure()) {
			// A partial I/O failure must never publish a warm in-memory
			// snapshot over the authoritative files on the next open.
			evictClosedStore(name);
			store.clearCachedRecords();
			return;
		}
		if (recordStores == null || recordStores.get(name) != store) {
			store.clearCachedRecords();
			return;
		}
		RecordStoreImpl.CacheSnapshot snapshot = store.detachCacheSnapshot();
		long bytes = snapshot.bytes;
		synchronized (closedStoreCache) {
			RecordStoreImpl.CacheSnapshot previous = closedStoreCache.remove(name);
			if (previous != null) {
				closedStoreCacheBytes -= previous.bytes;
				previous.clear();
			}
			if (bytes > MAX_CLOSED_STORE_BYTES) {
				snapshot.clear();
				return;
			}
			closedStoreCache.put(name, snapshot);
			closedStoreCacheBytes += bytes;
			while (closedStoreCache.size() > MAX_CLOSED_STORES
					|| closedStoreCacheBytes > MAX_CLOSED_CACHE_BYTES) {
				Iterator<Map.Entry<String, RecordStoreImpl.CacheSnapshot>> it =
						closedStoreCache.entrySet().iterator();
				if (!it.hasNext()) break;
				RecordStoreImpl.CacheSnapshot evicted = it.next().getValue();
				it.remove();
				closedStoreCacheBytes -= evicted.bytes;
				evicted.clear();
			}
		}
	}

	private RecordStoreImpl.CacheSnapshot takeClosedStore(String name) {
		synchronized (closedStoreCache) {
			RecordStoreImpl.CacheSnapshot snapshot = closedStoreCache.remove(name);
			if (snapshot != null) closedStoreCacheBytes -= snapshot.bytes;
			return snapshot;
		}
	}

	private void evictClosedStore(String name) {
		synchronized (closedStoreCache) {
			RecordStoreImpl.CacheSnapshot evicted = closedStoreCache.remove(name);
			if (evicted != null) {
				closedStoreCacheBytes -= evicted.bytes;
				evicted.clear();
			}
		}
	}


	private synchronized File getDataDir() {
		if (dataDir == null) {
			String root = System.getProperty("app.save.root");
			if (root == null) root = ".";
			dataDir = new File(root + "/rms");
		}
		return dataDir;
	}

	private static boolean forbiddenNameChar(char ch) {
		switch (ch) {
			case '\\': case '/': case ':': case '*': case '?':
			case '"': case '<': case '>': case '|': return true;
			default: return false;
		}
	}

	private static String sanitizeName(String name) {
		// Same character set as the original regex. Common names return
		// the original String with no regex, builder or new String.
		int length = name.length();
		int i = 0;
		while (i < length && !forbiddenNameChar(name.charAt(i))) i++;
		if (i == length) return name;
		StringBuilder clean = new StringBuilder(length);
		for (int j = 0; j < i; j++) clean.append(name.charAt(j));
		for (; i < length; i++) {
			char ch = name.charAt(i);
			if (!forbiddenNameChar(ch)) clean.append(ch);
		}
		return clean.toString();
	}

	@Override
	public String getName() {
		return "Android record store";
	}

	private synchronized void initializeIfNecessary() throws RecordStoreException {
		if (recordStores != null) return;
		File dir = getDataDir();
		if (!dir.isDirectory()) dir.mkdirs();
		String[] list = dir.list();
		if (list == null) throw new RecordStoreException("RMS directory unavailable");
		Map<String, Object> loaded = new ConcurrentHashMap<>();
		for (String fileName : list) {
			if (fileName.endsWith(RECORD_STORE_HEADER_SUFFIX)) {
				loaded.put(fileName.substring(0,
						fileName.length() - RECORD_STORE_HEADER_SUFFIX.length()), NULL_STORE);
			}
		}
		// Publish only a successful directory listing, so retry is possible.
		recordStores = loaded;
	}

	private static String checkedName(String name) throws RecordStoreException {
		if (name == null || name.length() == 0 || name.length() > 32 || name.indexOf(0) >= 0)
			throw new IllegalArgumentException("Invalid RMS store name");
		String clean = sanitizeName(name);
		if (clean.length() == 0) throw new IllegalArgumentException("Invalid RMS store name");
		return clean;
	}

	private RecordStoreImpl createMissingStore(String name) throws RecordStoreException {
		File dir = getDataDir();
		String[] files = dir.list();
		if (files == null) throw new RecordStoreException("RMS directory unavailable");
		for (String file : files) {
			// Preserve orphan records, including case aliases on iOS volumes.
			// Do not invent an empty header or attach them to a new store.
			if (isRecordFile(name, file) || isRecordFile(name.toLowerCase(), file.toLowerCase())) {
				RmsEventLog.note("READ_ERROR", name, -1, -1);
				throw new RecordStoreException("RMS header missing; original records preserved");
			}
		}
		RecordStoreImpl store = new RecordStoreImpl(this, name);
		store.setOpen();
		saveToDisk(store, -1);
		return store;
	}

	@Override
	public synchronized void deleteRecordStore(String recordStoreName) throws RecordStoreException {
		initializeIfNecessary();

		recordStoreName = checkedName(recordStoreName);
		Object value = recordStores.get(recordStoreName);
		if (value == null) {
			throw new RecordStoreNotFoundException(recordStoreName);
		}
		if (value instanceof RecordStoreImpl && ((RecordStoreImpl) value).isOpen()) {
			throw new RecordStoreException();
		}
		evictClosedStore(recordStoreName);
		recoverPending(recordStoreName);

		File dataDir = getDataDir();
		String headerName = getHeaderFileName(recordStoreName);
		String[] files = dataDir.list();
		if (files == null) throw new RecordStoreException("RMS directory unavailable");
		for (String name : files) {
			if (isRecordFile(recordStoreName, name)) {
				File target = new File(dataDir, name);
				if (target.exists() && !target.delete())
					throw new RecordStoreException("RMS record delete failed");
			}
		}
		File header = new File(dataDir, headerName);
		if (header.exists() && !header.delete())
			throw new RecordStoreException("RMS header delete failed");

		recordStores.remove(recordStoreName);
		RmsEventLog.note("DELETE_STORE", recordStoreName, -1, -1);
		System.out.println("[RMS] Store deleted");
	}

	@Override
	public synchronized RecordStore openRecordStore(String recordStoreName, boolean createIfNecessary)
			throws RecordStoreException {
		initializeIfNecessary();
		recordStoreName = checkedName(recordStoreName);

		RecordStoreImpl recordStoreImpl;
		Object value = recordStores.get(recordStoreName);
		if (value instanceof RecordStoreImpl && ((RecordStoreImpl) value).isOpen()) {
			if (((RecordStoreImpl) value).hasPersistenceFailure())
				throw new RecordStoreException("RMS write failed; close and reopen store");
			((RecordStoreImpl) value).setOpen();

			return (RecordStoreImpl) value;
		}
		if (value instanceof RecordStoreImpl) {
			RecordStoreImpl.CacheSnapshot snapshot = takeClosedStore(recordStoreName);
			if (snapshot != null) {
				recordStoreImpl = new RecordStoreImpl(this, snapshot);
				recordStoreImpl.setOpen();
				recordStores.put(recordStoreName, recordStoreImpl);

				return recordStoreImpl;
			}
		}

		boolean created = false;
		recoverPending(recordStoreName);
		String headerName = getHeaderFileName(recordStoreName);
		File headerFile = new File(getDataDir(), headerName);
		try (DataInputStream dis = new DataInputStream(new FileInputStream(headerFile))) {
			recordStoreImpl = new RecordStoreImpl(this);
			recordStoreImpl.readHeader(dis);
			if (!recordStoreName.equals(recordStoreImpl.getRecordStoreName()))
				throw new IOException("RMS header identity mismatch");
			recordStoreImpl.setOpen();
		} catch (FileNotFoundException e) {
			if (headerFile.exists()) {
				RmsEventLog.note("READ_ERROR", recordStoreName, -1, -1);
				throw new RecordStoreException("RMS header unreadable; original save preserved");
			}
			if (!createIfNecessary) {
				throw new RecordStoreNotFoundException(recordStoreName);
			}
			recordStoreImpl = createMissingStore(recordStoreName);
			created = true;
		} catch (IOException e) {
			// miniJVM's FileInputStream throws IOException (not FileNotFoundException)
			// when the file doesn't exist.  Check if the header file actually exists
			// to distinguish "file not found" from "truly broken header".
			if (headerFile.exists()) {
				// A broken existing header must never be rewritten with a new
				// empty store. Preserve save bytes for user recovery.
				RmsEventLog.note("READ_ERROR", recordStoreName, -1, -1);
				throw new RecordStoreException("RMS header unreadable; original save preserved");
			}
			if (!createIfNecessary) {
				throw new RecordStoreNotFoundException(recordStoreName);
			}
			recordStoreImpl = createMissingStore(recordStoreName);
			created = true;
		}

		// Publish only after all persisted records were actually read.
		// If a record is corrupt, the caller receives a failure and must
		// never reopen a half-populated in-memory store as if it were valid.
		synchronized (recordStoreImpl.recordsLock) {
			File dataDir = getDataDir();
			String[] files = dataDir.list();
			if (files == null) throw new RecordStoreException("RMS directory unavailable");
			if (files != null) {
				for (String name : files) {
					if (isRecordFile(recordStoreName, name)) {
						File file = new File(dataDir, name);
						try (DataInputStream dis = new DataInputStream(new FileInputStream(file))) {
							recordStoreImpl.readRecord(dis, recordIdFromFile(recordStoreName, name), file.length());
						} catch (IOException e) {
							// No fake zero-byte records. Keep the original disk data
							// unchanged; report an actual RMS failure to the MIDlet.
							RmsEventLog.note("READ_ERROR", recordStoreName, -1, -1);
							throw new RecordStoreException("RMS record unreadable; original save preserved");
						}
					}
				}
			}

		}

		recordStores.put(recordStoreName, recordStoreImpl);
		if (created) RmsEventLog.note("CREATE", recordStoreName, -1, -1);
		return recordStoreImpl;
	}

	@Override
	public synchronized String[] listRecordStores() {
		try { initializeIfNecessary(); }
		catch (RecordStoreException e) { return null; }

		String[] result = recordStores.keySet().toArray(new String[0]);

		if (result.length > 0) {
			return result;
		} else {
			return null;
		}
	}

	@Override
	public void deleteRecord(RecordStoreImpl recordStoreImpl, int recordId)
			throws RecordStoreException {
		deleteFromDisk(recordStoreImpl, recordId);
	}

	@Override
	public void loadRecord(RecordStoreImpl recordStoreImpl, int recordId)
			throws RecordStoreException {
		String recordName = getRecordFileName(recordStoreImpl.getName(), recordId);
		File file = new File(getDataDir(), recordName);
		try (DataInputStream dis = new DataInputStream(new FileInputStream(file))) {
			recordStoreImpl.readRecord(dis, recordId, file.length());
		} catch (FileNotFoundException e) {
			throw new InvalidRecordIDException();
		} catch (IOException e) {
			RmsEventLog.note("READ_ERROR", recordStoreImpl.getName(), recordId, -1);
			throw new RecordStoreException("RMS record read failed; original save preserved");
		}
	}

	@Override
	public void saveRecord(RecordStoreImpl recordStoreImpl, int recordId)
			throws RecordStoreException {
		saveToDisk(recordStoreImpl, recordId);
	}

	// The existing .rsh/.rsr bytes are unchanged. A staged header renamed
	// to .rsh.pending.<id> (or .rsh.deleting.<id>) is the commit intent.
	// After that rename, interruption is handled by idempotent roll-forward,
	// never by deleting the only staged copy. No per-record extra data file
	// is written beyond the existing record/header temporaries.
	private File temporary(File target) {
		return new File(target.getPath() + ".tmp");
	}

	private void writeStage(RecordStoreImpl store, int id, File staged) throws IOException {
		try (DataOutputStream dos = new DataOutputStream(new FileOutputStream(staged))) {
			if (id == -1) store.writeHeader(dos);
			else store.writeRecord(dos, id);
			dos.flush();
		}
		// miniJVM stream close does not necessarily report an OS write error.
		// Validate the staged bytes before touching a live file.
		RecordStoreImpl check = new RecordStoreImpl(this);
		try (DataInputStream dis = new DataInputStream(new FileInputStream(staged))) {
			if (id == -1) {
				check.readHeader(dis);
				if (!store.getRecordStoreName().equals(check.getRecordStoreName()))
					throw new IOException("RMS staged header mismatch");
			} else {
				byte[] bytes = store.records.get(id); // caller owns recordsLock
				if (bytes == null) throw new IOException("RMS record missing");
				int expected = bytes.length;
				int actualId = dis.readInt();
				dis.readInt();
				int size = dis.readInt();
				if (actualId != id || size != expected || staged.length() != 12L + size)
					throw new IOException("RMS staged record mismatch");
			}
		}
	}

	private void renameChecked(File staged, File target) throws IOException {
		if (!staged.renameTo(target)) throw new IOException("RMS rename failed");
	}

	private void finishPending(String name, int id, boolean deleting, File marker, boolean validate)
			throws IOException {
		File header = new File(getDataDir(), getHeaderFileName(name));
		File target = new File(getDataDir(), getRecordFileName(name, id));
		File staged = temporary(target);
		// A corrupt marker must not trigger a deletion or overwrite.
		RecordStoreImpl check = null;
		if (validate) {
			check = new RecordStoreImpl(this);
			try (DataInputStream dis = new DataInputStream(new FileInputStream(marker))) {
				check.readHeader(dis);
				if (!name.equals(check.getRecordStoreName()))
					throw new IOException("RMS pending header mismatch");
			}
		}
		if (deleting) {
			if (target.exists() && !target.delete()) throw new IOException("RMS delete failed");
		} else {
			// If the staged file is gone, its atomic rename may already have
			// completed before the previous process stopped.
			File source = staged.exists() ? staged : target;
			if (validate) {
				try (DataInputStream dis = new DataInputStream(new FileInputStream(source))) {
					check.readRecord(dis, id, source.length());
				}
			} else if (!staged.exists()) throw new IOException("RMS staged record disappeared");
			if (source == staged) renameChecked(staged, target);
		}
		// Last rename both commits the metadata and consumes the marker.
		renameChecked(marker, header);
	}

	private void recoverPending(String name) throws RecordStoreException {
		File dir = getDataDir();
		String[] files = dir.list();
		if (files == null) throw new RecordStoreException("RMS directory unavailable");
		String writePrefix = getHeaderFileName(name) + ".pending.";
		String deletePrefix = getHeaderFileName(name) + ".deleting.";
		File marker = null;
		boolean deleting = false;
		int id = 0;
		try {
			for (String file : files) {
				boolean del = file.startsWith(deletePrefix);
				if (!del && !file.startsWith(writePrefix)) continue;
				String suffix = file.substring((del ? deletePrefix : writePrefix).length());
				int candidate = Integer.parseInt(suffix);
				if (candidate <= 0 || !Integer.toString(candidate).equals(suffix) || marker != null)
					throw new IOException("Invalid or multiple RMS pending transactions");
				marker = new File(dir, file);
				id = candidate;
				deleting = del;
			}
			if (marker != null) finishPending(name, id, deleting, marker, true);
		} catch (IOException e) {
			RmsEventLog.note("READ_ERROR", name, id, -1);
			throw new RecordStoreException("RMS pending transaction unreadable; files preserved");
		} catch (NumberFormatException e) {
			RmsEventLog.note("READ_ERROR", name, id, -1);
			throw new RecordStoreException("RMS pending transaction name invalid; files preserved");
		}
	}

	private void commitRecord(RecordStoreImpl store, int id, boolean deleting)
			throws IOException {
		String name = store.getRecordStoreName();
		File header = new File(getDataDir(), getHeaderFileName(name));
		File headerStage = temporary(header);
		File target = id > 0 ? new File(getDataDir(), getRecordFileName(name, id)) : null;
		File recordStage = target == null ? null : temporary(target);
		File marker = id > 0 ? new File(header.getPath() +
				(deleting ? ".deleting." : ".pending.") + id) : null;
		boolean prepared = false;
		try {
			if (marker != null && marker.exists()) throw new IOException("RMS transaction already pending");
			// Stage both files before the first destructive operation.
			if (recordStage != null && !deleting) writeStage(store, id, recordStage);
			writeStage(store, -1, headerStage);
			if (marker == null) {
				renameChecked(headerStage, header);
			} else {
				renameChecked(headerStage, marker);
				prepared = true;
				finishPending(name, id, deleting, marker, false);
			}
		} finally {
			if (!prepared && (marker == null || !marker.exists())) {
				if (headerStage.exists()) headerStage.delete();
				if (recordStage != null && !deleting && recordStage.exists()) recordStage.delete();
			}
		}
	}

	private synchronized void deleteFromDisk(RecordStoreImpl recordStore, int recordId)
			throws RecordStoreException {
		String name = recordStore.getName();
		try {
			commitRecord(recordStore, recordId, true);
		} catch (IOException e) {
			recordStore.notePersistenceFailure();
			RmsEventLog.note("DELETE_ERROR", name, recordId, -1);
			throw new RecordStoreException("RMS delete failed; reopen store");
		}
		RmsEventLog.note("DELETE_RECORD", name, recordId, -1);
	}

	private synchronized void saveToDisk(RecordStoreImpl recordStore, int recordId)
			throws RecordStoreException {
		String name = recordStore.getName();
		try {
			commitRecord(recordStore, recordId, false);
		} catch (IOException e) {
			recordStore.notePersistenceFailure();
			RmsEventLog.note("SAVE_ERROR", name, recordId, -1);
			throw new RecordStoreException("RMS write failed; reopen store");
		}
		if (recordId != -1) {
			byte[] data;
			synchronized (recordStore.recordsLock) { data = recordStore.records.get(recordId); }
			RmsEventLog.note("SAVE", name, recordId, data == null ? -1 : data.length);
		}
	}

	@Override
	public int getSizeAvailable(RecordStoreImpl recordStoreImpl) {
		// TODO should return free space on device
		return 1024 * 1024;
	}

	// Exact on-disk grammar: <store>.<positive decimal record ID>.rsr.
	// Store names may contain dots; prefix-only matches cross store boundaries.
	private static int recordIdFromFile(String store, String name) throws IOException {
		try {
			return Integer.parseInt(name.substring(store.length()+1,
				name.length()-RECORD_STORE_RECORD_SUFFIX.length()));
		} catch (NumberFormatException e) {
			throw new IOException("Invalid RMS record ID");
		}
	}
	private static boolean isRecordFile(String store, String name) {
		String prefix = store + ".";
		if (!name.startsWith(prefix) || !name.endsWith(RECORD_STORE_RECORD_SUFFIX)) return false;
		int start = prefix.length(), end = name.length() - RECORD_STORE_RECORD_SUFFIX.length();
		if (start >= end || name.charAt(start) == '0') return false;
		for (int i = start; i < end; i++) {
			char c = name.charAt(i);
			if (c < '0' || c > '9') return false;
		}
		return true;
	}

	private String getHeaderFileName(String recordStoreName) {
		return recordStoreName + RECORD_STORE_HEADER_SUFFIX;
	}

	private String getRecordFileName(String recordStoreName, int recordId) {
		return recordStoreName + "." + recordId + RECORD_STORE_RECORD_SUFFIX;
	}
}
