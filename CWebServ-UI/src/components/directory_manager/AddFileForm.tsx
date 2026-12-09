import { useContext, useState } from "react"
import { FileTreeContext } from "../../providers/FileTreeProvider"
import { Alert, Button, Form, FormCheck, FormControl, FormGroup, FormLabel, Modal, ModalBody, ModalDialog, ModalFooter, ModalHeader } from "react-bootstrap"
import { postDirectory, postFile, webroot, type FileData } from "../../utils/RequestUtils"
import { CSRFContext } from "../../providers/CSRFProvider"
import { FileModalContext } from "../../providers/AddFileModalProvider"
import useFileTree from "../../hooks/useFileTree"
import useFileModal from "../../hooks/useFileModal"
import { AxiosError } from "axios"
import useAlerts from "../../hooks/useAlerts"


export default function addFileForm({ filePath, name, show }: { filePath: string[], name: string, show: boolean }) {
    const { addFile } = useFileTree()
    const { hideModal } = useFileModal()
    const {addAlert} = useAlerts()

    const csrf = useContext(CSRFContext)

    const [file, setFile] = useState(null)
    const [fileName, setFileName] = useState(name)
    const [isDir, setIsDir] = useState(false)

    const [error, setError] = useState("")
    const file_path_str = `${webroot}/${filePath.join("/")}`

    return <Modal show={show}><ModalDialog >
        <ModalHeader>
            {error && <Alert variant="danger">{error}</Alert>}
        </ModalHeader>
        <ModalBody>
            <Form>
                <FormGroup>
                    <FormLabel htmlFor="fileName">File name:</FormLabel>
                    <FormControl id="fileName" name="fileName" type="text" onChange={(e) => {
                        e.stopPropagation()
                        setFileName(e.target.value)
                    }} value={fileName} />
                </FormGroup>
                <FormGroup>
                    <FormLabel htmlFor="fileInp">File:</FormLabel>
                    <FormControl disabled={isDir} id="fileInp" name="fileInp" type="file" onChange={(e) => {
                        e.stopPropagation()
                        const file = (e.currentTarget as HTMLInputElement).files[0]
                        setFile(file)
                        setFileName(file.name)
                    }} />
                </FormGroup>
                <FormGroup>
                    <FormLabel htmlFor="isDirInp">Directory?</FormLabel>
                    <FormCheck name="isDirInp" id="isDirInp" type="switch" onChange={(e) => {
                        e.stopPropagation()
                        setIsDir((e.currentTarget as HTMLInputElement).checked)
                    }} checked={isDir} />
                </FormGroup>
            </Form>
        </ModalBody>
        <ModalFooter>
            <Button type="button" onClick={async (e) => {
                e.stopPropagation()
                if (!fileName) {
                    setError("Please Enter a filename!")
                    return
                }
                if (!file && !isDir) {
                    setError("Please Enter a file!")
                    return

                }

                if (isDir) {
                    const newFile = await postDirectory(file_path_str, fileName, csrf)
                    addFile(filePath, newFile)
                    return
                }
                const reader = new FileReader()
                reader.onload = async (e) => {
                    try {
                        const data = reader.result as ArrayBuffer
                        const newFile: FileData = await postFile(file_path_str, fileName, data, csrf)
                        addFile(filePath, newFile)
                        hideModal()
                    } catch (e) {
                        if (e instanceof AxiosError){
                            addAlert(((e as AxiosError).response.data)as string, "ERROR")
                            return
                        }
                        addAlert(e, "ERROR")
                    }
                };
                reader.readAsArrayBuffer(file)

            }} variant="success">Add File</Button>
            <Button type="button" onClick={(e) => {
                e.stopPropagation()
                hideModal()
            }} variant="success">Cancel</Button>
        </ModalFooter>
    </ModalDialog></Modal>

}
