// SPDX-License-Identifier: GPL-2.0-only
#include <linux/file.h>
#include <linux/fs.h>
#include <linux/mm.h>
#include <linux/mman.h>
#include <linux/sched/signal.h>
#include <linux/shmem_fs.h>
#include <linux/slab.h>
#include "policy.h"
#include "property_views.h"

atomic64_t property_views = ATOMIC64_INIT(0);
atomic64_t property_failures = ATOMIC64_INIT(0);
atomic64_t property_remaps = ATOMIC64_INIT(0);
atomic64_t remap_failures = ATOMIC64_INIT(0);

static int property_kind(struct file *file)
{
	char buffer[ADBHIDE_PATH_LIMIT], *path = d_path(&file->f_path, buffer, sizeof(buffer));
	if (IS_ERR(path)) return 0;
	if (!strcmp(path, "/dev/__properties__/u:object_r:init_service_status_prop:s0")) return 1;
	if (!strcmp(path, "/dev/__properties__/u:object_r:usb_control_prop:s0")) return 2;
	if (!strcmp(path, "/dev/__properties__/u:object_r:system_prop:s0")) return 3;
	return 0;
}

static struct file *create_view(struct file *original)
{
	struct file *writer = NULL, *result = ERR_PTR(-EIO);
	const char *names[] = {NULL, "init_service_status_prop", "usb_control_prop", "system_prop"};
	void *buffer = NULL;
	loff_t size = i_size_read(file_inode(original)), position;
	int kind = property_kind(original), count, attempt;
	if (!kind || original->f_mode & (FMODE_WRITE | FMODE_PATH)) return ERR_PTR(-ENOENT);
	if (size != 131072) goto out;
	buffer = kvmalloc(size * 2, GFP_KERNEL);
	if (!buffer) goto out;
	for (attempt = 0; attempt < 3; attempt++) {
		position = 0;
		if (kernel_read(original, buffer, size, &position) != size) goto out;
		position = 0;
		if (kernel_read(original, (char *)buffer + size, size, &position) != size) goto out;
		if (!memcmp(buffer, (char *)buffer + size, size) && !adbhide_validate_snapshot(buffer, size)) break;
	}
	if (attempt == 3) goto out;
	if (kind == 1) count = adbhide_mask_property(buffer, size, "init.svc.adbd", "stopped");
	else if (kind == 3) count = adbhide_mask_property(buffer, size, "persist.sys.usb.config", "mtp");
	else {
		int a = adbhide_mask_property(buffer, size, "sys.usb.state", "mtp");
		int b = adbhide_mask_property(buffer, size, "sys.usb.config", "mtp");
		count = a < 0 || b < 0 ? -EINVAL : a + b;
	}
	if (count <= 0) goto out;
	writer = shmem_file_setup(names[kind], size, VM_NORESERVE);
	if (IS_ERR(writer)) { writer = NULL; goto out; }
	position = 0;
	if (kernel_write(writer, buffer, size, &position) != size) goto out;
	i_uid_write(file_inode(writer), 0);
	i_gid_write(file_inode(writer), 0);
	file_inode(writer)->i_mode = S_IFREG | 0444;
	result = dentry_open(&writer->f_path, O_RDONLY | O_LARGEFILE, current_cred());
out:
	if (IS_ERR(result)) atomic64_inc(&property_failures);
	if (writer) fput(writer);
	kvfree(buffer);
	return result;
}

void adbhide_property_fd(unsigned int fd)
{
	struct file *original = fget(fd), *view;
	if (!original) return;
	view = create_view(original);
	if (!IS_ERR(view)) {
		if (!replace_fd(fd, view, get_close_on_exec(fd) ? O_CLOEXEC : 0))
			atomic64_inc(&property_views);
		else atomic64_inc(&property_failures);
		fput(view);
	}
	fput(original);
}

/* Called only after a root-to-target UID transition, before the forked app starts. */
void adbhide_remap_inherited(void)
{
	struct saved_mapping { struct file *file; unsigned long start, size; } saved[8];
	struct mm_struct *mm = current->mm;
	struct vm_area_struct *vma;
	unsigned long next = 0, address;
	unsigned int count = 0, i;
	struct file *view;
	if (!mm || atomic_read(&mm->mm_users) != 1) return;
	mmap_read_lock(mm);
	while (count < ARRAY_SIZE(saved) && (vma = find_vma(mm, next))) {
		next = vma->vm_end;
		if (!vma->vm_file || vma->vm_pgoff || vma->vm_end - vma->vm_start != 131072 ||
		    (vma->vm_flags & (VM_WRITE | VM_EXEC)) || !property_kind(vma->vm_file)) continue;
		saved[count].file = get_file(vma->vm_file);
		saved[count].start = vma->vm_start;
		saved[count++].size = vma->vm_end - vma->vm_start;
	}
	mmap_read_unlock(mm);
	for (i = 0; i < count; i++) {
		view = create_view(saved[i].file);
		if (IS_ERR(view)) { atomic64_inc(&remap_failures); fput(saved[i].file); continue; }
		address = vm_mmap(view, saved[i].start, saved[i].size, PROT_READ, MAP_SHARED | MAP_FIXED, 0);
		if (address == saved[i].start) atomic64_inc(&property_remaps);
		else {
			atomic64_inc(&remap_failures);
			address = vm_mmap(saved[i].file, saved[i].start, saved[i].size,
					  PROT_READ, MAP_SHARED | MAP_FIXED, 0);
			if (address != saved[i].start) force_sig(SIGKILL);
		}
		fput(view);
		fput(saved[i].file);
	}
}
