#include "core/Shm.h"

bool Shm::TripleBuffer::init(const char* const service, const size_t size)
{
	if (shared != nullptr)
		return true;

	//As large as a struct of the state and the slots would be.
	const size_t bytes = (sizeof(state_t) + 3 * size + alignof(state_t) - 1) / alignof(state_t) * alignof(state_t);

	char path[128] = {};
	const int length = snprintf(path, sizeof(path), "/control.%s", service);
	if (length < 0 || static_cast<size_t>(length) >= sizeof(path))
		return false;

	const int file = shm_open(path, O_CREAT | O_RDWR, 0600);
	if (file < 0)
		return false;

	//One program at a time sizes the object and, when it is new, sets its state.
	void* mapped = MAP_FAILED;
	if (flock(file, LOCK_EX) == 0)
	{
		if (ftruncate(file, bytes) == 0)
			mapped = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);

		if (mapped != MAP_FAILED)
		{
			state_t* const state = static_cast<state_t*>(mapped);
			if (state->magic != magic)
			{
				state->middle.store(1);
				state->back = 0;
				state->front = 2;
				state->magic = magic;
			}
		}
		flock(file, LOCK_UN);
	}
	close(file);

	if (mapped == MAP_FAILED)
		return false;

	shared = static_cast<state_t*>(mapped);
	this->size = size;
	return true;
}
