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

import java.util.Collections;
import java.util.HashMap;
import java.util.Map;
import java.util.Vector;

import javax.microedition.rms.InvalidRecordIDException;
import javax.microedition.rms.RecordComparator;
import javax.microedition.rms.RecordEnumeration;
import javax.microedition.rms.RecordFilter;
import javax.microedition.rms.RecordListener;
import javax.microedition.rms.RecordStore;
import javax.microedition.rms.RecordStoreException;
import javax.microedition.rms.RecordStoreNotOpenException;

public class RecordEnumerationImpl implements RecordEnumeration {
	private final RecordStoreImpl recordStoreImpl;
	private final RecordFilter filter;
	private final RecordComparator comparator;
	private boolean keepUpdated;
	private boolean destroyed;
	private long rebuildGeneration;
	private Vector<EnumerationRecord> enumerationRecords = new Vector<>();
	private int currentRecord;

	private final RecordListener recordListener = new RecordListener() {

		@Override
		public void recordAdded(RecordStore recordStore, int recordId) {
			rebuildFromListener();
		}

		@Override
		public void recordChanged(RecordStore recordStore, int recordId) {
			rebuildFromListener();
		}

		@Override
		public void recordDeleted(RecordStore recordStore, int recordId) {
			rebuildFromListener();
		}

	};

	public RecordEnumerationImpl(RecordStoreImpl recordStoreImpl, RecordFilter filter,
								 RecordComparator comparator, boolean keepUpdated) {
		this.recordStoreImpl = recordStoreImpl;
		this.filter = filter;
		this.comparator = comparator;
		this.keepUpdated = keepUpdated;
		// Subscribe before taking the initial snapshot; no lost update
		// between initial rebuild and listener registration.
		if (keepUpdated) recordStoreImpl.addRecordListener(recordListener);
		rebuild();
	}

	@Override
	public synchronized int numRecords() {
		return enumerationRecords.size();
	}

	@Override
	public synchronized byte[] nextRecord() throws RecordStoreException {
		if (!recordStoreImpl.isOpen()) {
			throw new RecordStoreNotOpenException();
		}

		if (currentRecord >= numRecords()) {
			throw new InvalidRecordIDException();
		}

		byte[] result = enumerationRecords.elementAt(currentRecord).value.clone();
		currentRecord++;

		return result;
	}

	@Override
	public synchronized int nextRecordId() throws InvalidRecordIDException {
		if (currentRecord >= numRecords()) {
			throw new InvalidRecordIDException();
		}

		int result = enumerationRecords.elementAt(currentRecord).recordId;
		currentRecord++;

		return result;
	}

	@Override
	public synchronized byte[] previousRecord() throws RecordStoreException {
		if (!recordStoreImpl.isOpen()) {
			throw new RecordStoreNotOpenException();
		}
		if (currentRecord <= 0) {
			throw new InvalidRecordIDException();
		}

		currentRecord--;

		return enumerationRecords.elementAt(currentRecord).value.clone();
	}

	@Override
	public synchronized int previousRecordId() throws InvalidRecordIDException {
		if (currentRecord <= 0) {
			throw new InvalidRecordIDException();
		}

		currentRecord--;

		return enumerationRecords.elementAt(currentRecord).recordId;
	}

	@Override
	public synchronized boolean hasNextElement() {
		return currentRecord < numRecords();
	}

	@Override
	public synchronized boolean hasPreviousElement() {
		return currentRecord > 0;
	}

	@Override
	public synchronized void reset() {
		currentRecord = 0;
	}

	@Override
	public void rebuild() {
		rebuildInternal(false);
	}

	private void rebuildFromListener() {
		rebuildInternal(true);
	}

	private void rebuildInternal(boolean fromListener) {
		final long generation;
		synchronized (this) {
			if (destroyed || (fromListener && !keepUpdated)) return;
			generation = ++rebuildGeneration;
		}
		// User filters/comparators can call RMS recursively. Never invoke
		// them under recordsLock (manager -> records is the write order).
		HashMap<Integer, byte[]> snapshot;
		synchronized (recordStoreImpl.recordsLock) {
			snapshot = new HashMap<>(recordStoreImpl.records);
		}
		Vector<EnumerationRecord> next = new Vector<>();
		for (Map.Entry<Integer, byte[]> entry : snapshot.entrySet()) {
			byte[] data = entry.getValue();
			if (filter != null && !filter.matches(data.clone())) continue;
			next.add(new EnumerationRecord(entry.getKey(), data));
		}
		if (comparator != null) {
			Collections.sort(next, (lhs, rhs) -> comparator.compare(lhs.value.clone(), rhs.value.clone()));
		}
		synchronized (this) {
			// A slower, older rebuild must not replace a newer snapshot,
			// or resurrect a destroyed enumeration.
			if (destroyed || generation != rebuildGeneration) return;
			enumerationRecords = next;
			if (currentRecord > enumerationRecords.size()) currentRecord = enumerationRecords.size();
		}
	}

	@Override
	public void keepUpdated(boolean keepUpdated) {
		synchronized (this) {
			if (destroyed || this.keepUpdated == keepUpdated) return;
			this.keepUpdated = keepUpdated;
			++rebuildGeneration;
			if (keepUpdated) recordStoreImpl.addRecordListener(recordListener);
			else recordStoreImpl.removeRecordListener(recordListener);
		}
		// Call user filter/comparator only outside the enumeration lock.
		if (keepUpdated) rebuildFromListener();
	}

	@Override
	public synchronized boolean isKeptUpdated() {
		return keepUpdated;
	}

	@Override
	public synchronized void destroy() {
		if (destroyed) return;
		destroyed = true;
		++rebuildGeneration;
		recordStoreImpl.removeRecordListener(recordListener);
		keepUpdated = false;
		enumerationRecords.removeAllElements();
		currentRecord = 0;
	}

	static class EnumerationRecord {
		final int recordId;
		final byte[] value;

		EnumerationRecord(int recordId, byte[] value) {
			this.recordId = recordId;
			this.value = value;
		}
	}
}
